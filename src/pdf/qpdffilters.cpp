// MIT License - see LICENSE
//
// The standard stream filters of PDF (ISO 32000-2, 7.4) and the standard security handler (7.6.4): RC4, AES and
// the password algorithms of revisions 2 to 6.
#include "qpdfobject_p.h"

#include <QtCore/qcryptographichash.h>
#include <QtCore/qstring.h>

#include <array>
#include <cstring>

#ifdef NT_HAVE_ZLIB
#include <zlib.h>
#endif

namespace QtPdfPrivate {

namespace {

int param(const Object &params, const char *key, int fallback) {
    const Object &v = params[key];
    return v.isNumber() ? v.toInt(fallback) : fallback;
}

bool inflateData(const QByteArray &in, QByteArray *out) {
#ifdef NT_HAVE_ZLIB
    for (int attempt = 0; attempt < 2; ++attempt) {
        z_stream z;
        std::memset(&z, 0, sizeof z);
        // The second attempt reads raw deflate data, which some writers produce without the zlib header.
        if (inflateInit2(&z, attempt == 0 ? 15 + 32 : -15) != Z_OK)
            return false;
        out->clear();
        z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.constData()));
        z.avail_in = static_cast<uInt>(in.size());
        char buffer[16384];
        int r = Z_OK;
        while (r == Z_OK) {
            z.next_out = reinterpret_cast<Bytef *>(buffer);
            z.avail_out = sizeof buffer;
            r = inflate(&z, Z_NO_FLUSH);
            out->append(buffer, static_cast<qsizetype>(sizeof buffer - z.avail_out));
            if (r == Z_BUF_ERROR && z.avail_in == 0)
                break;
            if (out->size() > (qsizetype(1) << 30))
                break;
        }
        inflateEnd(&z);
        if (r == Z_STREAM_END || (r == Z_BUF_ERROR && !out->isEmpty()))
            return true;
        // A damaged stream: keep what was inflated, unless the header was the problem.
        if (!out->isEmpty())
            return true;
    }
    return false;
#else
    Q_UNUSED(in);
    Q_UNUSED(out);
    return false;
#endif
}

bool lzwDecode(const QByteArray &in, int earlyChange, QByteArray *out) {
    std::vector<QByteArray> table;
    const auto reset = [&] {
        table.clear();
        table.reserve(4096);
        for (int i = 0; i < 256; ++i)
            table.emplace_back(1, static_cast<char>(i));
        table.emplace_back(); // 256: clear
        table.emplace_back(); // 257: end
    };
    reset();
    const auto *u = reinterpret_cast<const unsigned char *>(in.constData());
    const qsizetype n = in.size();
    quint32 bits = 0;
    int bitCount = 0;
    qsizetype pos = 0;
    int codeLength = 9;
    QByteArray previous;
    bool havePrevious = false;
    for (;;) {
        while (bitCount < codeLength && pos < n) {
            bits = (bits << 8) | u[pos++];
            bitCount += 8;
        }
        if (bitCount < codeLength)
            break;
        const int code = static_cast<int>((bits >> (bitCount - codeLength)) & ((1u << codeLength) - 1));
        bitCount -= codeLength;
        if (code == 256) {
            reset();
            codeLength = 9;
            havePrevious = false;
            continue;
        }
        if (code == 257)
            break;
        QByteArray entry;
        if (code < static_cast<int>(table.size())) {
            entry = table[static_cast<std::size_t>(code)];
            if (havePrevious)
                table.push_back(previous + entry.at(0));
        } else if (havePrevious && code == static_cast<int>(table.size())) {
            entry = previous + previous.at(0);
            table.push_back(entry);
        } else {
            return false;
        }
        out->append(entry);
        previous = entry;
        havePrevious = true;
        const int size = static_cast<int>(table.size()) + earlyChange;
        if (size >= 2048)
            codeLength = 12;
        else if (size >= 1024)
            codeLength = 11;
        else if (size >= 512)
            codeLength = 10;
        if (table.size() >= 4096) {
            // Writers are expected to clear the table before it fills; keep the last code length.
            table.resize(4095);
        }
    }
    return true;
}

bool asciiHexDecode(const QByteArray &in, QByteArray *out) {
    int high = -1;
    for (char c : in) {
        if (c == '>')
            break;
        int v = -1;
        if (c >= '0' && c <= '9')
            v = c - '0';
        else if (c >= 'a' && c <= 'f')
            v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            v = c - 'A' + 10;
        if (v < 0)
            continue;
        if (high < 0) {
            high = v;
        } else {
            out->append(static_cast<char>((high << 4) | v));
            high = -1;
        }
    }
    if (high >= 0)
        out->append(static_cast<char>(high << 4));
    return true;
}

bool ascii85Decode(const QByteArray &in, QByteArray *out) {
    quint32 tuple = 0;
    int count = 0;
    qsizetype i = 0;
    if (in.startsWith("<~"))
        i = 2;
    for (; i < in.size(); ++i) {
        const char c = in.at(i);
        if (c == '~')
            break;
        if (isWhite(c))
            continue;
        if (c == 'z' && count == 0) {
            out->append(4, '\0');
            continue;
        }
        if (c < '!' || c > 'u')
            return false;
        tuple = tuple * 85 + static_cast<quint32>(c - '!');
        if (++count == 5) {
            for (int s = 24; s >= 0; s -= 8)
                out->append(static_cast<char>((tuple >> s) & 0xff));
            tuple = 0;
            count = 0;
        }
    }
    if (count > 1) {
        for (int k = count; k < 5; ++k)
            tuple = tuple * 85 + 84;
        for (int k = 0; k < count - 1; ++k)
            out->append(static_cast<char>((tuple >> (24 - 8 * k)) & 0xff));
    }
    return true;
}

bool runLengthDecode(const QByteArray &in, QByteArray *out) {
    const auto *u = reinterpret_cast<const unsigned char *>(in.constData());
    const qsizetype n = in.size();
    qsizetype i = 0;
    while (i < n) {
        const int length = u[i++];
        if (length == 128)
            break;
        if (length < 128) {
            const qsizetype count = std::min<qsizetype>(length + 1, n - i);
            out->append(in.constData() + i, count);
            i += count;
        } else if (i < n) {
            out->append(257 - length, static_cast<char>(u[i++]));
        }
    }
    return true;
}

// Undoes the TIFF or PNG predictor of Flate and LZW data.
QByteArray unpredict(const QByteArray &in, const Object &params) {
    const int predictor = param(params, "Predictor", 1);
    if (predictor <= 1)
        return in;
    const int colors = qBound(1, param(params, "Colors", 1), 32);
    const int bpc = qBound(1, param(params, "BitsPerComponent", 8), 16);
    const int columns = qBound(1, param(params, "Columns", 1), 1 << 24);
    const qsizetype bytesPerPixel = std::max<qsizetype>(1, (colors * bpc + 7) / 8);
    const qsizetype rowLength = (static_cast<qsizetype>(colors) * bpc * columns + 7) / 8;
    QByteArray out;
    const auto *u = reinterpret_cast<const unsigned char *>(in.constData());
    if (predictor == 2) {
        out = in;
        auto *o = reinterpret_cast<unsigned char *>(out.data());
        if (bpc != 8 && bpc != 16)
            return in;
        for (qsizetype row = 0; row + rowLength <= out.size(); row += rowLength) {
            if (bpc == 8) {
                for (qsizetype i = bytesPerPixel; i < rowLength; ++i)
                    o[row + i] = static_cast<unsigned char>(o[row + i] + o[row + i - bytesPerPixel]);
            } else {
                for (qsizetype i = bytesPerPixel; i + 1 < rowLength; i += 2) {
                    const int a = (o[row + i] << 8) | o[row + i + 1];
                    const int b = (o[row + i - bytesPerPixel] << 8) | o[row + i - bytesPerPixel + 1];
                    const int v = (a + b) & 0xffff;
                    o[row + i] = static_cast<unsigned char>(v >> 8);
                    o[row + i + 1] = static_cast<unsigned char>(v & 0xff);
                }
            }
        }
        return out;
    }
    std::vector<unsigned char> previous(static_cast<std::size_t>(rowLength), 0);
    std::vector<unsigned char> row(static_cast<std::size_t>(rowLength), 0);
    out.reserve(in.size());
    qsizetype pos = 0;
    while (pos < in.size()) {
        const int type = u[pos++];
        const qsizetype available = std::min(rowLength, in.size() - pos);
        std::memcpy(row.data(), u + pos, static_cast<std::size_t>(available));
        std::fill(row.begin() + available, row.end(), 0);
        pos += available;
        for (qsizetype i = 0; i < rowLength; ++i) {
            const auto ui = static_cast<std::size_t>(i);
            const int left = i >= bytesPerPixel ? row[ui - static_cast<std::size_t>(bytesPerPixel)] : 0;
            const int up = previous[ui];
            const int upLeft = i >= bytesPerPixel ? previous[ui - static_cast<std::size_t>(bytesPerPixel)] : 0;
            int v = row[ui];
            switch (type) {
            case 1:
                v += left;
                break;
            case 2:
                v += up;
                break;
            case 3:
                v += (left + up) / 2;
                break;
            case 4: {
                const int p = left + up - upLeft;
                const int pa = std::abs(p - left);
                const int pb = std::abs(p - up);
                const int pc = std::abs(p - upLeft);
                v += (pa <= pb && pa <= pc) ? left : (pb <= pc ? up : upLeft);
                break;
            }
            default:
                break;
            }
            row[ui] = static_cast<unsigned char>(v & 0xff);
        }
        out.append(reinterpret_cast<const char *>(row.data()), available);
        previous = row;
    }
    return out;
}

} // namespace

bool isImageFilter(const QByteArray &name) {
    return name == "DCTDecode" || name == "DCT" || name == "JPXDecode" || name == "CCITTFaxDecode" || name == "CCF" ||
           name == "JBIG2Decode";
}

bool decodeFilter(const QByteArray &name, const QByteArray &in, const Object &params, QByteArray *out) {
    out->clear();
    if (name == "FlateDecode" || name == "Fl") {
        QByteArray raw;
        const bool ok = inflateData(in, &raw);
        *out = unpredict(raw, params);
        return ok;
    }
    if (name == "LZWDecode" || name == "LZW") {
        QByteArray raw;
        const bool ok = lzwDecode(in, param(params, "EarlyChange", 1) ? 1 : 0, &raw);
        *out = unpredict(raw, params);
        return ok;
    }
    if (name == "ASCIIHexDecode" || name == "AHx")
        return asciiHexDecode(in, out);
    if (name == "ASCII85Decode" || name == "A85")
        return ascii85Decode(in, out);
    if (name == "RunLengthDecode" || name == "RL")
        return runLengthDecode(in, out);
    if (name == "Crypt") {
        *out = in;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------
// RC4 and AES

QByteArray rc4(const QByteArray &key, const QByteArray &data) {
    std::array<unsigned char, 256> s{};
    for (int i = 0; i < 256; ++i)
        s[static_cast<std::size_t>(i)] = static_cast<unsigned char>(i);
    if (key.isEmpty())
        return data;
    const auto *k = reinterpret_cast<const unsigned char *>(key.constData());
    std::size_t j = 0;
    for (std::size_t i = 0; i < 256; ++i) {
        j = (j + s[i] + k[i % static_cast<std::size_t>(key.size())]) & 0xff;
        std::swap(s[i], s[j]);
    }
    QByteArray out = data;
    auto *o = reinterpret_cast<unsigned char *>(out.data());
    std::size_t i = 0;
    j = 0;
    for (qsizetype n = 0; n < out.size(); ++n) {
        i = (i + 1) & 0xff;
        j = (j + s[i]) & 0xff;
        std::swap(s[i], s[j]);
        o[n] = static_cast<unsigned char>(o[n] ^ s[(s[i] + s[j]) & 0xff]);
    }
    return out;
}

namespace {

// AES (FIPS 197). The S-box is computed from its definition: the multiplicative inverse in GF(2^8) followed by
// the affine transformation.
struct AesTables {
    unsigned char sbox[256];
    unsigned char inverse[256];
    AesTables() {
        unsigned char p = 1;
        unsigned char q = 1;
        do {
            // p goes through the multiplicative group with generator 3, q through the inverses.
            p = static_cast<unsigned char>(p ^ (p << 1) ^ ((p & 0x80) ? 0x1b : 0));
            q = static_cast<unsigned char>(q ^ (q << 1));
            q = static_cast<unsigned char>(q ^ (q << 2));
            q = static_cast<unsigned char>(q ^ (q << 4));
            if (q & 0x80)
                q ^= 0x09;
            const auto rotl = [](unsigned char x, int s) {
                return static_cast<unsigned char>((x << s) | (x >> (8 - s)));
            };
            const unsigned char x =
                static_cast<unsigned char>(q ^ rotl(q, 1) ^ rotl(q, 2) ^ rotl(q, 3) ^ rotl(q, 4) ^ 0x63);
            sbox[p] = x;
        } while (p != 1);
        sbox[0] = 0x63;
        for (int i = 0; i < 256; ++i)
            inverse[sbox[i]] = static_cast<unsigned char>(i);
    }
};

const AesTables &aes() {
    static const AesTables tables;
    return tables;
}

unsigned char xtime(unsigned char x) { return static_cast<unsigned char>((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }

unsigned char mul(unsigned char a, unsigned char b) {
    unsigned char r = 0;
    while (b) {
        if (b & 1)
            r ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return r;
}

class Aes {
public:
    explicit Aes(const QByteArray &key) {
        const int nk = static_cast<int>(key.size() / 4); // 4 or 8 words
        m_rounds = nk + 6;
        const int total = 4 * (m_rounds + 1);
        m_w.resize(static_cast<std::size_t>(total) * 4);
        std::memcpy(m_w.data(), key.constData(), static_cast<std::size_t>(nk) * 4);
        unsigned char rcon = 1;
        const AesTables &t = aes();
        for (int i = nk; i < total; ++i) {
            unsigned char temp[4];
            std::memcpy(temp, &m_w[static_cast<std::size_t>(i - 1) * 4], 4);
            if (i % nk == 0) {
                const unsigned char first = temp[0];
                temp[0] = static_cast<unsigned char>(t.sbox[temp[1]] ^ rcon);
                temp[1] = t.sbox[temp[2]];
                temp[2] = t.sbox[temp[3]];
                temp[3] = t.sbox[first];
                rcon = xtime(rcon);
            } else if (nk > 6 && i % nk == 4) {
                for (unsigned char &b : temp)
                    b = t.sbox[b];
            }
            for (int k = 0; k < 4; ++k)
                m_w[static_cast<std::size_t>(i) * 4 + static_cast<std::size_t>(k)] = static_cast<unsigned char>(
                    m_w[static_cast<std::size_t>(i - nk) * 4 + static_cast<std::size_t>(k)] ^ temp[k]);
        }
    }

    void encrypt(unsigned char *s) const {
        const AesTables &t = aes();
        addRoundKey(s, 0);
        for (int round = 1; round <= m_rounds; ++round) {
            for (int i = 0; i < 16; ++i)
                s[i] = t.sbox[s[i]];
            shiftRows(s);
            if (round != m_rounds) {
                for (int c = 0; c < 4; ++c) {
                    unsigned char *col = s + 4 * c;
                    const unsigned char a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
                    col[0] = static_cast<unsigned char>(xtime(a0) ^ (xtime(a1) ^ a1) ^ a2 ^ a3);
                    col[1] = static_cast<unsigned char>(a0 ^ xtime(a1) ^ (xtime(a2) ^ a2) ^ a3);
                    col[2] = static_cast<unsigned char>(a0 ^ a1 ^ xtime(a2) ^ (xtime(a3) ^ a3));
                    col[3] = static_cast<unsigned char>((xtime(a0) ^ a0) ^ a1 ^ a2 ^ xtime(a3));
                }
            }
            addRoundKey(s, round);
        }
    }

    void decrypt(unsigned char *s) const {
        const AesTables &t = aes();
        addRoundKey(s, m_rounds);
        for (int round = m_rounds - 1; round >= 0; --round) {
            inverseShiftRows(s);
            for (int i = 0; i < 16; ++i)
                s[i] = t.inverse[s[i]];
            addRoundKey(s, round);
            if (round != 0) {
                for (int c = 0; c < 4; ++c) {
                    unsigned char *col = s + 4 * c;
                    const unsigned char a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
                    col[0] = static_cast<unsigned char>(mul(a0, 14) ^ mul(a1, 11) ^ mul(a2, 13) ^ mul(a3, 9));
                    col[1] = static_cast<unsigned char>(mul(a0, 9) ^ mul(a1, 14) ^ mul(a2, 11) ^ mul(a3, 13));
                    col[2] = static_cast<unsigned char>(mul(a0, 13) ^ mul(a1, 9) ^ mul(a2, 14) ^ mul(a3, 11));
                    col[3] = static_cast<unsigned char>(mul(a0, 11) ^ mul(a1, 13) ^ mul(a2, 9) ^ mul(a3, 14));
                }
            }
        }
    }

private:
    void addRoundKey(unsigned char *s, int round) const {
        for (int i = 0; i < 16; ++i)
            s[i] ^= m_w[static_cast<std::size_t>(round) * 16 + static_cast<std::size_t>(i)];
    }
    static void shiftRows(unsigned char *s) {
        unsigned char t[16];
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                t[4 * c + r] = s[4 * ((c + r) % 4) + r];
        std::memcpy(s, t, 16);
    }
    static void inverseShiftRows(unsigned char *s) {
        unsigned char t[16];
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                t[4 * ((c + r) % 4) + r] = s[4 * c + r];
        std::memcpy(s, t, 16);
    }

    std::vector<unsigned char> m_w;
    int m_rounds = 10;
};

bool validAesKey(const QByteArray &key) { return key.size() == 16 || key.size() == 24 || key.size() == 32; }

} // namespace

QByteArray aesCbcDecrypt(const QByteArray &key, const QByteArray &data, bool padded) {
    if (!validAesKey(key) || data.size() < 32 || data.size() % 16 != 0) {
        if (!validAesKey(key) || data.size() < 16)
            return QByteArray();
        // Truncated data: decrypt the whole blocks.
    }
    const Aes cipher(key);
    const auto *in = reinterpret_cast<const unsigned char *>(data.constData());
    const qsizetype blocks = data.size() / 16;
    QByteArray out(static_cast<qsizetype>((blocks - 1) * 16), '\0');
    auto *o = reinterpret_cast<unsigned char *>(out.data());
    for (qsizetype b = 1; b < blocks; ++b) {
        unsigned char block[16];
        std::memcpy(block, in + b * 16, 16);
        cipher.decrypt(block);
        for (int i = 0; i < 16; ++i)
            o[(b - 1) * 16 + i] = static_cast<unsigned char>(block[i] ^ in[(b - 1) * 16 + i]);
    }
    if (padded && !out.isEmpty()) {
        const int pad = static_cast<unsigned char>(out.at(out.size() - 1));
        if (pad >= 1 && pad <= 16 && pad <= out.size())
            out.chop(pad);
    }
    return out;
}

QByteArray aesCbcEncrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &data) {
    if (!validAesKey(key) || iv.size() != 16 || data.size() % 16 != 0)
        return QByteArray();
    const Aes cipher(key);
    QByteArray out = data;
    auto *o = reinterpret_cast<unsigned char *>(out.data());
    unsigned char chain[16];
    std::memcpy(chain, iv.constData(), 16);
    for (qsizetype b = 0; b < out.size() / 16; ++b) {
        for (int i = 0; i < 16; ++i)
            o[b * 16 + i] ^= chain[i];
        cipher.encrypt(o + b * 16);
        std::memcpy(chain, o + b * 16, 16);
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// The standard security handler

namespace {

const unsigned char PasswordPadding[32] = {0x28, 0xbf, 0x4e, 0x5e, 0x4e, 0x75, 0x8a, 0x41, 0x64, 0x00, 0x4e,
                                           0x56, 0xff, 0xfa, 0x01, 0x08, 0x2e, 0x2e, 0x00, 0xb6, 0xd0, 0x68,
                                           0x3e, 0x80, 0x2f, 0x0c, 0xa9, 0xfe, 0x64, 0x53, 0x69, 0x7a};

QByteArray padPassword(const QByteArray &password) {
    QByteArray out = password.left(32);
    out.append(reinterpret_cast<const char *>(PasswordPadding), 32 - out.size());
    return out;
}

QByteArray md5(const QByteArray &data) { return QCryptographicHash::hash(data, QCryptographicHash::Md5); }

QByteArray xorKey(const QByteArray &key, int value) {
    QByteArray out = key;
    for (char &c : out)
        c = static_cast<char>(c ^ value);
    return out;
}

// Algorithm 2: the file key of revisions 2 to 4.
QByteArray fileKey(const QByteArray &password, const QByteArray &owner, quint32 permissions, const QByteArray &id,
                   int revision, int length, bool encryptMetadata) {
    QByteArray input = padPassword(password);
    input += owner.left(32);
    for (int i = 0; i < 4; ++i)
        input += static_cast<char>((permissions >> (8 * i)) & 0xff);
    input += id;
    if (revision >= 4 && !encryptMetadata)
        input += QByteArray(4, '\xff');
    QByteArray hash = md5(input);
    if (revision >= 3) {
        for (int i = 0; i < 50; ++i)
            hash = md5(hash.left(length));
    }
    return hash.left(length);
}

// Algorithms 4 and 5: the /U entry that `key` gives.
bool checkUser(const QByteArray &key, const QByteArray &user, const QByteArray &id, int revision) {
    if (revision == 2)
        return rc4(key, QByteArray(reinterpret_cast<const char *>(PasswordPadding), 32)) == user.left(32);
    QByteArray value = md5(QByteArray(reinterpret_cast<const char *>(PasswordPadding), 32) + id);
    for (int i = 0; i < 20; ++i)
        value = rc4(xorKey(key, i), value);
    return value.left(16) == user.left(16);
}

// Algorithm 2.B of ISO 32000-2: the hash of revision 6.
QByteArray hash2B(const QByteArray &password, const QByteArray &salt, const QByteArray &userData) {
    QByteArray k = QCryptographicHash::hash(password + salt + userData, QCryptographicHash::Sha256);
    int round = 0;
    QByteArray e;
    while (round < 64 || static_cast<unsigned char>(e.at(e.size() - 1)) > round - 32) {
        QByteArray k1;
        const QByteArray unit = password + k + userData;
        k1.reserve(unit.size() * 64);
        for (int i = 0; i < 64; ++i)
            k1 += unit;
        e = aesCbcEncrypt(k.left(16), k.mid(16, 16), k1);
        if (e.isEmpty())
            return QByteArray();
        int sum = 0;
        for (int i = 0; i < 16; ++i)
            sum += static_cast<unsigned char>(e.at(i));
        const QCryptographicHash::Algorithm algorithm =
            sum % 3 == 0 ? QCryptographicHash::Sha256
                         : (sum % 3 == 1 ? QCryptographicHash::Sha384 : QCryptographicHash::Sha512);
        k = QCryptographicHash::hash(e, algorithm);
        ++round;
        if (round > 2048)
            break;
    }
    return k.left(32);
}

QByteArray hashV5(int revision, const QByteArray &password, const QByteArray &salt, const QByteArray &userData) {
    if (revision == 5)
        return QCryptographicHash::hash(password + salt + userData, QCryptographicHash::Sha256);
    return hash2B(password, salt, userData);
}

} // namespace

Security::Result Security::open(const Dict &encrypt, const QByteArray &fileId, const QByteArray &password) {
    const auto entry = [&](const char *key) {
        const auto it = encrypt.find(QByteArray(key));
        return it == encrypt.end() ? Object() : it->second;
    };
    if (!entry("Filter").isName("Standard"))
        return Result::Unsupported;
    const int v = entry("V").toInt(0);
    const int r = entry("R").toInt(2);
    const QByteArray o = entry("O").bytes;
    const QByteArray u = entry("U").bytes;
    const auto p = static_cast<quint32>(static_cast<qint32>(entry("P").integer));
    m_encryptMetadata = entry("EncryptMetadata").type != Object::Bool || entry("EncryptMetadata").boolean;

    if (v == 5 || r >= 5) {
        if (o.size() < 48 || u.size() < 48)
            return Result::Unsupported;
        m_streamMethod = Method::AESV3;
        m_stringMethod = Method::AESV3;
        const Object cf = entry("CF");
        const auto methodOf = [&](const Object &name) {
            if (name.isName("Identity"))
                return Method::None;
            const Object &filter = cf[name.bytes.constData()];
            const Object &cfm = filter["CFM"];
            return cfm.isName("None") ? Method::None : Method::AESV3;
        };
        if (!entry("StmF").isNull())
            m_streamMethod = methodOf(entry("StmF"));
        if (!entry("StrF").isNull())
            m_stringMethod = methodOf(entry("StrF"));
        const QByteArray pw = password.left(127);
        const QByteArray userKey = u.left(48);
        const QByteArray zeroIv(16, '\0');
        if (hashV5(r, pw, o.mid(32, 8), userKey) == o.left(32)) {
            const QByteArray k = hashV5(r, pw, o.mid(40, 8), userKey);
            m_key = aesCbcDecrypt(k, zeroIv + entry("OE").bytes.left(32), false);
        } else if (hashV5(r, pw, u.mid(32, 8), QByteArray()) == u.left(32)) {
            const QByteArray k = hashV5(r, pw, u.mid(40, 8), QByteArray());
            m_key = aesCbcDecrypt(k, zeroIv + entry("UE").bytes.left(32), false);
        } else {
            return Result::WrongPassword;
        }
        return m_key.size() == 32 ? Result::Ok : Result::Unsupported;
    }

    if (v < 1 || v > 4 || r < 2 || r > 4)
        return Result::Unsupported;
    int length = 5;
    if (v >= 2) {
        const int bits = entry("Length").toInt(40);
        length = qBound(5, bits / 8, 16);
    }
    if (v == 4) {
        const Object cf = entry("CF");
        const auto methodOf = [&](const Object &name, int *keyLength) {
            if (name.isNull() || name.isName("Identity"))
                return Method::None;
            const Object &filter = cf[name.bytes.constData()];
            const Object &cfm = filter["CFM"];
            if (cfm.isName("AESV2")) {
                *keyLength = 16;
                return Method::AESV2;
            }
            if (cfm.isName("V2")) {
                const int l = filter["Length"].toInt(length);
                *keyLength = qBound(5, l > 16 ? l / 8 : l, 16);
                return Method::RC4;
            }
            return Method::None;
        };
        int keyLength = 16;
        m_streamMethod = methodOf(entry("StmF"), &keyLength);
        m_stringMethod = methodOf(entry("StrF"), &keyLength);
        length = keyLength;
    } else {
        m_streamMethod = Method::RC4;
        m_stringMethod = Method::RC4;
    }
    // Passwords of these revisions are in PDFDocEncoding, close to Latin-1.
    const QByteArray latin1 = QString::fromUtf8(password).toLatin1();
    const QByteArray candidates[2] = {latin1, password};
    for (const QByteArray &candidate : candidates) {
        QByteArray key = fileKey(candidate, o, p, fileId, r, length, m_encryptMetadata);
        if (checkUser(key, u, fileId, r)) {
            m_key = key;
            return Result::Ok;
        }
        // The owner password: it decrypts /O to the user password (algorithm 7).
        QByteArray ownerKey = md5(padPassword(candidate));
        if (r >= 3) {
            for (int i = 0; i < 50; ++i)
                ownerKey = md5(ownerKey);
        }
        ownerKey = ownerKey.left(length);
        QByteArray userPassword = o.left(32);
        if (r == 2) {
            userPassword = rc4(ownerKey, userPassword);
        } else {
            for (int i = 19; i >= 0; --i)
                userPassword = rc4(xorKey(ownerKey, i), userPassword);
        }
        key = fileKey(userPassword, o, p, fileId, r, length, m_encryptMetadata);
        if (checkUser(key, u, fileId, r)) {
            m_key = key;
            return Result::Ok;
        }
    }
    return Result::WrongPassword;
}

QByteArray Security::objectKey(int num, int gen, Method method) const {
    if (method == Method::AESV3)
        return m_key;
    QByteArray input = m_key;
    input += static_cast<char>(num & 0xff);
    input += static_cast<char>((num >> 8) & 0xff);
    input += static_cast<char>((num >> 16) & 0xff);
    input += static_cast<char>(gen & 0xff);
    input += static_cast<char>((gen >> 8) & 0xff);
    if (method == Method::AESV2)
        input += "sAlT";
    return md5(input).left(std::min<qsizetype>(m_key.size() + 5, 16));
}

QByteArray Security::decrypt(const QByteArray &data, int num, int gen, bool stream) const {
    const Method method = stream ? m_streamMethod : m_stringMethod;
    switch (method) {
    case Method::None:
        return data;
    case Method::RC4:
        return rc4(objectKey(num, gen, method), data);
    case Method::AESV2:
    case Method::AESV3:
        return aesCbcDecrypt(objectKey(num, gen, method), data);
    }
    return data;
}

} // namespace QtPdfPrivate
