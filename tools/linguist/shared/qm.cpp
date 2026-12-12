// MIT License - see LICENSE
//
// Writes .qm files. The layout follows what Qt's lrelease writes and Qt's QTranslator reads, observed byte for byte
// (Qt does not document it):
//
//   16-byte magic, then sections of a tag byte, a big-endian 32-bit length and the contents, in this order:
//   0xa7 language      UTF-8, if the TS file names one
//   0x96 dependencies  per catalogue: 32-bit byte count, UTF-16BE name
//   0x42 hashes        per message: 32-bit ELF hash of source text + disambiguation (UTF-8), 32-bit offset in the
//                      message section; sorted by hash, then offset
//   0x69 messages      per message: its translations (tag 3, UTF-16BE, 0xffffffff for an empty form), the
//                      disambiguation (8), the source text (6) and the context (7), both UTF-8, then 1
//   0x2f contexts      with -compress: 16-bit table size, that many 16-bit offsets (in units of two bytes) into a
//                      pool that starts with two zero bytes; per bucket, in bucket order, the contexts that hash
//                      to it (ELF hash modulo the size) in descending order, each a length byte and the UTF-8 bytes,
//                      padded to an even length
//   0x88 numerus rules the plural rules of the language, if it has more than one form
//
// Messages are sorted by context, source text and disambiguation. Of the messages written that share context and source
// text, the first one keeps no disambiguation, unless one of them, written or not, has none already: QTranslator finds
// it with or without.
// Messages of the empty context keep theirs. A plural message gets as many forms as the language has.
//
// With -compress a message also leaves out the fields that QTranslator does not need to tell it from its neighbours.
// For two messages, p counts the leading parts of (hash, context, source text, disambiguation) they share. A message
// whose next message has the same hash keeps the parts up to p(next) + 1; another keeps those up to p(previous), and
// all of them if that is below 2. "Up to 2" is the context alone, "up to 3" the context and source text.

#include "translator.h"

#include <QtCore/qhash.h>
#include <QtCore/qset.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <vector>

namespace NtLinguist {

namespace {

const unsigned char kMagic[16] = {0x3c, 0xb8, 0x64, 0x18, 0xca, 0xef, 0x9c, 0x95,
                                  0xcd, 0x21, 0x1c, 0xbf, 0x60, 0xa1, 0xbd, 0xdd};

enum Section : unsigned char {
    Contexts = 0x2f,
    Hashes = 0x42,
    Messages = 0x69,
    NumerusRules = 0x88,
    Dependencies = 0x96,
    Language = 0xa7
};
enum Tag : unsigned char { End = 1, Translation = 3, SourceText = 6, Context = 7, Comment = 8 };

void putU32(QByteArray *out, quint32 v) {
    out->append(static_cast<char>((v >> 24) & 0xff));
    out->append(static_cast<char>((v >> 16) & 0xff));
    out->append(static_cast<char>((v >> 8) & 0xff));
    out->append(static_cast<char>(v & 0xff));
}

void putU16(QByteArray *out, quint32 v) {
    out->append(static_cast<char>((v >> 8) & 0xff));
    out->append(static_cast<char>(v & 0xff));
}

QByteArray utf16be(const QString &s) {
    QByteArray out;
    out.reserve(s.size() * 2);
    for (const QChar c : s)
        putU16(&out, c.unicode());
    return out;
}

void putSection(QByteArray *out, Section tag, const QByteArray &body) {
    out->append(static_cast<char>(tag));
    putU32(out, static_cast<quint32>(body.size()));
    out->append(body);
}

void putField(QByteArray *out, Tag tag, const QByteArray &bytes) {
    out->append(static_cast<char>(tag));
    putU32(out, static_cast<quint32>(bytes.size()));
    out->append(bytes);
}

struct Entry {
    QByteArray context;
    QByteArray source;
    QByteArray comment;
    QStringList translations; // a null string is an empty form
    quint32 hash = 0;
};

// How many leading parts of (hash, context, source text, disambiguation) two messages share.
int commonParts(const Entry &a, const Entry &b) {
    if (a.hash != b.hash)
        return 0;
    if (a.context != b.context)
        return 1;
    if (a.source != b.source)
        return 2;
    if (a.comment != b.comment)
        return 3;
    return 4;
}

// The size of the table of contexts for `count` contexts.
quint32 contextTableSize(qsizetype count) {
    if (count < 60)
        return 151;
    if (count < 200)
        return 503;
    if (count < 750)
        return 1511;
    if (count < 2500)
        return 5003;
    if (count < 10000)
        return 15013;
    return static_cast<quint32>(count * 3 / 2);
}

// The contexts section, or an empty array if the pool is too large for 16-bit offsets.
QByteArray contextSection(const std::vector<Entry> &entries) {
    std::vector<QByteArray> contexts;
    for (const Entry &e : entries)
        contexts.push_back(e.context);
    std::sort(contexts.begin(), contexts.end());
    contexts.erase(std::unique(contexts.begin(), contexts.end()), contexts.end());
    const quint32 size = contextTableSize(static_cast<qsizetype>(contexts.size()));
    if (size > 0xffff)
        return QByteArray();
    std::map<quint32, std::vector<QByteArray>> buckets;
    for (const QByteArray &c : contexts)
        buckets[elfHash(c) % size].push_back(c);
    std::vector<quint32> offsets(size, 0);
    QByteArray pool(2, '\0');
    for (auto &[bucket, names] : buckets) {
        if (pool.size() / 2 > 0xffff)
            return QByteArray();
        offsets[bucket] = static_cast<quint32>(pool.size() / 2);
        std::sort(names.begin(), names.end(), std::greater<>());
        for (const QByteArray &name : names) {
            const QByteArray bytes = name.left(255);
            pool.append(static_cast<char>(bytes.size()));
            pool.append(bytes);
        }
        if (pool.size() % 2 != 0)
            pool.append('\0');
    }
    QByteArray out;
    putU16(&out, size);
    for (const quint32 o : offsets)
        putU16(&out, o);
    out.append(pool);
    return out;
}

} // namespace

quint32 elfHash(const QByteArray &bytes) {
    quint32 h = 0;
    for (const char ch : bytes) {
        h = (h << 4) + static_cast<uchar>(ch);
        const quint32 g = h & 0xf0000000u;
        if (g != 0)
            h ^= g >> 24;
        h &= ~g;
    }
    return h != 0 ? h : 1;
}

int numerusFormCount(const QString &language) {
    const QByteArray rules = numerusRules(language);
    return rules.isEmpty() ? 1 : static_cast<int>(rules.count('\xff')) + 2; // rules are separated by 0xff
}

int numerusForm(const QByteArray &rules, int n) {
    // A rule is a list of conditions joined by "and" (0xfd), lists joined by "or" (0xfe); "and" binds more tightly.
    // Rules are separated by 0xff. Each condition is an operator byte and one operand, two for a range.
    const auto *r = reinterpret_cast<const uchar *>(rules.constData());
    const qsizetype size = rules.size();
    qsizetype i = 0;
    int form = 0;
    const auto condition = [&](bool *value) {
        if (i + 1 >= size)
            return false;
        const uchar op = r[i++];
        int left = n;
        if (op & 0x10)
            left %= 10;
        else if (op & 0x20)
            left %= 100;
        else if (op & 0x40)
            while (left >= 1000)
                left /= 1000;
        const int right = r[i++];
        bool v = false;
        switch (op & 0x07) {
        case 1:
            v = left == right;
            break;
        case 2:
            v = left < right;
            break;
        case 3:
            v = left <= right;
            break;
        case 4:
            if (i >= size)
                return false;
            v = left >= right;
            v = left <= r[i++] && v; // the upper bound is read whatever the lower gives
            break;
        default:
            return false;
        }
        *value = (op & 0x08) ? !v : v;
        return true;
    };
    while (i < size) {
        bool any = false;
        for (;;) {
            bool all = true;
            for (;;) {
                bool v = false;
                if (!condition(&v))
                    return form;
                all = all && v;
                if (i >= size || r[i] != 0xfd)
                    break;
                ++i;
            }
            any = any || all;
            if (i >= size || r[i] != 0xfe)
                break;
            ++i;
        }
        if (any)
            return form;
        ++form;
        if (i >= size || r[i] != 0xff)
            return form;
        ++i;
    }
    return form;
}

QByteArray writeQm(const Translator &translator, const QmOptions &options, QmStats *stats) {
    QmStats local;
    QmStats &st = stats ? *stats : local;
    st = QmStats();

    // As lrelease does: first the messages identical to their source text go (with -removeidentical), then every
    // plural message gets as many forms as the language has, whatever its type.
    QList<Message> all;
    all.reserve(translator.messages.size());
    const int formCount = numerusFormCount(translator.language);
    for (const Message &m : translator.messages) {
        if (options.removeIdentical && m.translations.size() == 1 && m.translations.first() == m.sourceText)
            continue;
        Message copy = m;
        // Any message, also one that took the forms of a plural duplicate, loses the forms the language lacks.
        const int forms = copy.plural ? formCount : 1;
        if (copy.translations.size() > forms) {
            copy.translations.resize(forms);
            st.removedPluralForms = true;
        }
        if (copy.plural)
            while (copy.translations.size() < formCount)
                copy.translations.append(QString());
        all.append(std::move(copy));
    }

    // Context and source text of the messages of a named context that have no disambiguation, whatever their type.
    QSet<QString> bare;
    for (const Message &m : std::as_const(all))
        if (!m.context.isEmpty() && m.comment.isEmpty())
            bare.insert(m.context + QChar(0) + m.sourceText);

    std::vector<Entry> entries;
    for (qsizetype index = 0; index < all.size(); ++index) {
        const Message &m = all.at(index);
        if (m.type == Message::Type::Vanished || m.type == Message::Type::Obsolete)
            continue;
        const bool unfinished = m.type == Message::Type::Unfinished;
        const bool idBased = !m.id.isEmpty() && m.context.isEmpty();
        QStringList forms = m.translations;
        if (unfinished) {
            // An untranslated id-based message shows its source text, its "engineering English".
            if (m.translations.value(0).isEmpty() && !options.markUntranslated && !idBased) { // the first form decides
                ++st.untranslated;
                continue;
            }
            if (options.noUnfinished)
                continue;
        }
        if (unfinished && (options.markUntranslated || idBased))
            for (QString &f : forms)
                if (f.isEmpty())
                    f = (options.markUntranslated ? options.untranslatedPrefix : QString()) + m.sourceText;
        for (QString &f : forms)
            if (f.isEmpty())
                f = QString(); // written as an empty form

        Entry e;
        if (idBased) {
            // An id-based message: the id is its source text, and it has no context or disambiguation.
            e.source = m.id.toUtf8();
            if (!m.comment.isEmpty())
                ++st.droppedComments;
        } else {
            e.context = m.context.toUtf8();
            e.source = m.sourceText.toUtf8();
            e.comment = m.comment.toUtf8();
            // Of the messages written that share context and source text, the first keeps no disambiguation,
            // unless a message of any type has none.
            const QString key = m.context + QChar(0) + m.sourceText;
            if (!e.context.isEmpty() && !bare.contains(key)) {
                bare.insert(key);
                e.comment.clear();
            }
        }
        e.translations = forms;
        entries.push_back(std::move(e));
        if (unfinished)
            ++st.unfinished;
        else
            ++st.finished;
    }

    // Messages that are the same for QTranslator (two ids with one text) are counted, and the first one is written.
    {
        QSet<QByteArray> seen;
        std::vector<Entry> unique;
        for (Entry &e : entries) {
            const QByteArray key = e.context + '\0' + e.source + '\0' + e.comment;
            if (seen.contains(key))
                continue;
            seen.insert(key);
            unique.push_back(std::move(e));
        }
        entries = std::move(unique);
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        if (a.context != b.context)
            return a.context < b.context;
        if (a.source != b.source)
            return a.source < b.source;
        return a.comment < b.comment;
    });

    for (Entry &e : entries)
        e.hash = elfHash(e.source + e.comment);
    QByteArray messages;
    std::vector<std::pair<quint32, quint32>> hashes;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const Entry &e = entries[i];
        int parts = 4; // the context, source text and disambiguation
        if (options.compress) {
            const int next = i + 1 < entries.size() ? commonParts(e, entries[i + 1]) : 0;
            const int previous = i > 0 ? commonParts(entries[i - 1], e) : 0;
            parts = next > 0 ? next + 1 : previous;
            if (parts < 2)
                parts = 4;
        }
        hashes.emplace_back(e.hash, static_cast<quint32>(messages.size()));
        for (const QString &t : e.translations) {
            if (t.isNull()) {
                messages.append(static_cast<char>(Translation));
                putU32(&messages, 0xffffffffu);
            } else {
                putField(&messages, Translation, utf16be(t));
            }
        }
        if (parts >= 4)
            putField(&messages, Comment, e.comment);
        if (parts >= 3)
            putField(&messages, SourceText, e.source);
        putField(&messages, Context, e.context);
        messages.append(static_cast<char>(End));
    }
    std::sort(hashes.begin(), hashes.end());

    QByteArray out(reinterpret_cast<const char *>(kMagic), sizeof kMagic);
    if (!translator.language.isEmpty())
        putSection(&out, Language, translator.language.toUtf8());
    if (!translator.dependencies.isEmpty()) {
        QByteArray body;
        for (const QString &d : translator.dependencies) {
            const QByteArray name = utf16be(d);
            putU32(&body, static_cast<quint32>(name.size()));
            body.append(name);
        }
        putSection(&out, Dependencies, body);
    }
    if (!entries.empty()) {
        QByteArray table;
        for (const auto &[hash, offset] : hashes) {
            putU32(&table, hash);
            putU32(&table, offset);
        }
        putSection(&out, Hashes, table);
        putSection(&out, Messages, messages);
    }
    if (options.compress) {
        const QByteArray contexts = contextSection(entries);
        if (contexts.isEmpty())
            st.tooManyContexts = true;
        else
            putSection(&out, Contexts, contexts);
    }
    const QByteArray rules = numerusRules(translator.language);
    if (!rules.isEmpty())
        putSection(&out, NumerusRules, rules);
    return out;
}

bool readQm(const QByteArray &data, Translator *translator, QString *error) {
    const auto u32 = [&](qsizetype at) {
        const auto b = [&](qsizetype i) { return static_cast<quint32>(static_cast<unsigned char>(data.at(at + i))); };
        return (b(0) << 24) | (b(1) << 16) | (b(2) << 8) | b(3);
    };
    if (data.size() < 16 || std::memcmp(data.constData(), kMagic, 16) != 0) {
        *error = QStringLiteral("QM-Format error: magic marker missing");
        return false;
    }
    const auto utf16 = [](const QByteArray &bytes) {
        QString s;
        for (qsizetype i = 0; i + 1 < bytes.size(); i += 2)
            s += QChar(static_cast<char16_t>((static_cast<unsigned char>(bytes.at(i)) << 8) |
                                             static_cast<unsigned char>(bytes.at(i + 1))));
        return s;
    };
    const auto u32bytes = [](const QByteArray &bytes, qsizetype i) {
        return (static_cast<quint32>(static_cast<unsigned char>(bytes.at(i))) << 24) |
               (static_cast<quint32>(static_cast<unsigned char>(bytes.at(i + 1))) << 16) |
               (static_cast<quint32>(static_cast<unsigned char>(bytes.at(i + 2))) << 8) |
               static_cast<quint32>(static_cast<unsigned char>(bytes.at(i + 3)));
    };
    QList<qsizetype> offsets;
    QByteArray messages;
    qsizetype at = 16;
    while (at + 5 <= data.size()) {
        const auto tag = static_cast<unsigned char>(data.at(at));
        const qsizetype length = static_cast<qsizetype>(u32(at + 1));
        at += 5;
        if (length > data.size() - at) {
            error->clear(); // lconvert says nothing about a file cut short
            return false;
        }
        const QByteArray body = data.mid(at, length);
        at += length;
        if (tag == Language) {
            translator->language = QString::fromUtf8(body);
        } else if (tag == Dependencies) {
            for (qsizetype i = 0; i + 4 <= body.size();) {
                const auto n =
                    static_cast<qsizetype>((static_cast<quint32>(static_cast<unsigned char>(body.at(i))) << 24) |
                                           (static_cast<quint32>(static_cast<unsigned char>(body.at(i + 1))) << 16) |
                                           (static_cast<quint32>(static_cast<unsigned char>(body.at(i + 2))) << 8) |
                                           static_cast<quint32>(static_cast<unsigned char>(body.at(i + 3))));
                translator->dependencies.append(utf16(body.mid(i + 4, n)));
                i += 4 + n;
            }
        } else if (tag == Hashes) {
            for (qsizetype i = 0; i + 8 <= body.size(); i += 8)
                offsets.append(static_cast<qsizetype>(u32(at - length + i + 4)));
        } else if (tag == Messages) {
            messages = body;
        }
    }
    // As lconvert does, the messages in the order of the hash table: by hash.
    Message previous;
    for (const qsizetype offset : std::as_const(offsets)) {
        // A field a compressed file leaves out is that of the message before.
        Message m;
        m.context = previous.context;
        m.sourceText = previous.sourceText;
        m.comment = previous.comment;
        for (qsizetype i = offset; i < messages.size();) {
            const auto field = static_cast<unsigned char>(messages.at(i++));
            if (field == End)
                break;
            if (i + 4 > messages.size())
                break;
            const quint32 n = u32bytes(messages, i);
            i += 4;
            if (field == Translation && n == 0xffffffffU) { // an empty form
                m.translations.append(QString());
                continue;
            }
            const QByteArray bytes = messages.mid(i, static_cast<qsizetype>(n));
            i += static_cast<qsizetype>(n);
            if (field == Translation)
                m.translations.append(utf16(bytes));
            else if (field == SourceText)
                m.sourceText = QString::fromUtf8(bytes);
            else if (field == Context)
                m.context = QString::fromUtf8(bytes);
            else if (field == Comment)
                m.comment = QString::fromUtf8(bytes);
        }
        // A plural message of a language with one form is told by its %n.
        m.plural = m.translations.size() > 1 ||
                   (numerusFormCount(translator->language) == 1 && m.sourceText.contains(QLatin1String("%n")));
        if (m.translations.isEmpty())
            m.translations.append(QString());
        previous = m;
        translator->messages.append(m);
    }
    return true;
}

} // namespace NtLinguist
