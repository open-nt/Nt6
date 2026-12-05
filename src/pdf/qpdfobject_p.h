// MIT License - see LICENSE
//
// The object layer of Nt PDF: the objects of ISO 32000, the lexer that reads them, the cross-reference
// table that finds them in a file, the stream filters and the standard security handler. Everything here
// follows the published PDF specification; nothing is taken from another implementation.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qglobal.h>
#include <QtCore/qstring.h>

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace QtPdfPrivate {

struct Object;
using Array = std::vector<Object>;
using Dict = std::map<QByteArray, Object>;

// A PDF object. Arrays and dictionaries are shared, so copying an object is cheap.
struct Object {
    enum Type : unsigned char { Null, Bool, Int, Real, String, Name, ArrayType, DictType, Stream, Ref, Keyword };

    Type type = Null;
    bool boolean = false;
    qint64 integer = 0; // Int, and the object number of a Ref
    double real = 0.0;
    int gen = 0;      // the generation of a Ref
    QByteArray bytes; // String, Name and Keyword; the raw (encoded) data of a Stream
    std::shared_ptr<Array> array;
    std::shared_ptr<Dict> dict; // DictType and Stream

    bool isNull() const { return type == Null; }
    bool isNumber() const { return type == Int || type == Real; }
    bool isName() const { return type == Name; }
    bool isName(const char *name) const { return type == Name && bytes == name; }
    bool isString() const { return type == String; }
    bool isArray() const { return type == ArrayType && array; }
    bool isDict() const { return (type == DictType || type == Stream) && dict; }
    bool isStream() const { return type == Stream && dict; }
    bool isRef() const { return type == Ref; }
    bool isKeyword(const char *word) const { return type == Keyword && bytes == word; }

    double number(double fallback = 0.0) const {
        if (type == Int)
            return static_cast<double>(integer);
        return type == Real ? real : fallback;
    }
    int toInt(int fallback = 0) const;
    // The entry `key` of a dictionary or stream, unresolved; a null object if there is none.
    const Object &operator[](const char *key) const;
    const Array &items() const;
    std::size_t size() const { return isArray() ? array->size() : 0; }
    const Object &at(std::size_t i) const;

    static Object makeInt(qint64 v) {
        Object o;
        o.type = Int;
        o.integer = v;
        return o;
    }
    static Object makeReal(double v) {
        Object o;
        o.type = Real;
        o.real = v;
        return o;
    }
    static Object makeName(const QByteArray &name) {
        Object o;
        o.type = Name;
        o.bytes = name;
        return o;
    }
    static Object makeString(const QByteArray &s) {
        Object o;
        o.type = String;
        o.bytes = s;
        return o;
    }
    static Object makeArray() {
        Object o;
        o.type = ArrayType;
        o.array = std::make_shared<Array>();
        return o;
    }
    static Object makeDict() {
        Object o;
        o.type = DictType;
        o.dict = std::make_shared<Dict>();
        return o;
    }
};

const Object &nullObject();

// Character classes of PDF.
inline bool isWhite(char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0'; }
inline bool isDelimiter(char c) {
    return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' ||
           c == '%';
}

// Reads objects from bytes: file bodies, object streams and content streams.
class Lexer {
public:
    Lexer(const char *data, qsizetype size, qsizetype pos = 0) : m_data(data), m_size(size), m_pos(pos) {}

    qsizetype pos() const { return m_pos; }
    void setPos(qsizetype pos) { m_pos = qBound<qsizetype>(0, pos, m_size); }
    bool atEnd();
    void skipWhite();
    // Reads one object. With `refs`, "n g R" becomes a reference. A bare word becomes a Keyword. Returns false at
    // the end of the data or on an error.
    bool read(Object *out, bool refs = true, int depth = 0);
    // Reads the data of an inline image after its dictionary (the lexer stands after the keyword ID): up to EI.
    // `expected` is the length of unfiltered data, or -1 if it is not known.
    QByteArray readInlineImageData(qsizetype expected = -1);
    const char *data() const { return m_data; }
    qsizetype size() const { return m_size; }

private:
    bool readNumberOrKeyword(Object *out);
    QByteArray readLiteralString();
    QByteArray readHexString();
    QByteArray readName();

    const char *m_data;
    qsizetype m_size;
    qsizetype m_pos;
};

// Decodes the filter `name` with its parameters. Returns false if the filter is not supported or the data is
// damaged beyond repair; what could be decoded is still in `out`.
bool decodeFilter(const QByteArray &name, const QByteArray &in, const Object &params, QByteArray *out);
// Filters that leave their data encoded for the image decoder.
bool isImageFilter(const QByteArray &name);

// The standard security handler (ISO 32000-2, 7.6.4): RC4 and AES.
class Security {
public:
    enum class Result { Ok, WrongPassword, Unsupported };
    // Reads the /Encrypt dictionary; `fileId` is the first string of the trailer's /ID.
    Result open(const Dict &encrypt, const QByteArray &fileId, const QByteArray &password);
    // Decrypts the data of a string or stream of object `num` `gen`.
    QByteArray decrypt(const QByteArray &data, int num, int gen, bool stream) const;
    bool encryptsMetadata() const { return m_encryptMetadata; }

private:
    enum class Method { None, RC4, AESV2, AESV3 };
    QByteArray objectKey(int num, int gen, Method method) const;
    QByteArray m_key;
    Method m_streamMethod = Method::RC4;
    Method m_stringMethod = Method::RC4;
    bool m_encryptMetadata = true;
};

// Cryptographic building blocks, exposed for the tests.
QByteArray rc4(const QByteArray &key, const QByteArray &data);
// AES in CBC mode. Decryption takes the IV from the first 16 bytes and removes the padding.
QByteArray aesCbcDecrypt(const QByteArray &key, const QByteArray &data, bool padded = true);
QByteArray aesCbcEncrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &data);

// A page in the page tree, with the attributes it inherits.
struct PageInfo {
    Object dict;
    Object resources;
    double box[4] = {0, 0, 612, 792}; // the crop box, clipped to the media box
    int rotate = 0;                   // 0, 90, 180 or 270
    int objectNumber = 0;
    // The size of the page as it is shown, in points, with the rotation applied.
    double displayWidth() const;
    double displayHeight() const;
};

// A PDF file: its cross-reference table, its objects, and its page tree.
class File {
public:
    enum class OpenError { None, Format, Password, Security };

    OpenError open(const QByteArray &data, const QByteArray &password);
    bool isOpen() const { return m_open; }

    // Follows references; anything else is returned as it is.
    Object resolve(const Object &o) const;
    // The entry `key` of `dict`, resolved.
    Object get(const Object &dict, const char *key) const;
    Object object(int num) const;
    // The decoded data of a stream. Image filters (DCT and the like) are left in place when `keepImage` is
    // set; `lastFilter` receives the one that stopped decoding.
    QByteArray streamData(const Object &stream, QByteArray *lastFilter = nullptr, bool keepImage = false) const;

    const Object &trailer() const { return m_trailer; }
    Object catalog() const { return get(m_trailer, "Root"); }
    int pageCount() const { return static_cast<int>(m_pages.size()); }
    const PageInfo &page(int index) const { return m_pages.at(static_cast<std::size_t>(index)); }
    // The index of the page whose dictionary is object `num`, or -1.
    int pageIndexOfObject(int num) const;

    // A text string: PDFDocEncoding, or UTF-16 or UTF-8 with a byte order mark.
    static QString textString(const QByteArray &bytes);

private:
    struct Entry {
        qint64 offset = -1; // in the file, or the index in the object stream
        int gen = 0;
        int stream = -1; // the object stream that holds the object, or -1
        bool used = false;
    };
    bool readXref(qint64 offset, int depth);
    bool readXrefTable(Lexer &lexer);
    bool readXrefStream(const Object &stream);
    bool reconstruct();
    void setEntry(int num, const Entry &e, bool overwrite);
    Object loadObject(int num, int depth) const;
    Object parseIndirect(qint64 offset, int expectedNum, int *gen, int depth) const;
    Object fromObjectStream(int streamNum, int index, int num, int depth) const;
    void decryptObject(Object *o, int num, int gen) const;
    Object resolveDepth(const Object &o, int depth) const;
    void collectPages(const Object &node, const Object &resources, const double *media, const double *crop, int rotate,
                      int depth, std::vector<int> &visiting);

    QByteArray m_data;
    std::vector<Entry> m_xref;
    Object m_trailer;
    std::unique_ptr<Security> m_security;
    int m_encryptObject = -1;
    std::vector<PageInfo> m_pages;
    std::unordered_map<int, int> m_pageByObject;
    bool m_open = false;

    mutable std::recursive_mutex m_mutex;
    mutable std::unordered_map<int, Object> m_cache;
    struct ObjectStream {
        QByteArray data;
        std::vector<std::pair<int, qint64>> offsets; // object number, offset in data
        qint64 first = 0;
    };
    mutable std::unordered_map<int, std::shared_ptr<ObjectStream>> m_objectStreams;
};

} // namespace QtPdfPrivate
