// MIT License - see LICENSE
//
// The names of the plural forms of each language, as the message editor of linguist 6.10 shows them ("Translation
// to polski (Paucal)"), recorded from it for every language of plurals.cpp; do not edit by hand.

#include "translator.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <string_view>

namespace NtLinguist {

namespace {

// The sets of names.
constexpr std::array<std::array<const char *, 6>, 9> kSets = {{
    {{"Singular", "Plural"}},
    {{"Nullar", "Singular", "Dual", "Minority Plural", "Plural", "Plural (100-102, ...)"}},
    {{"Singular", "Dual", "Plural"}},
    {{"Singular", "Paucal", "Plural"}},
    {{"Nullar", "Singular", "Dual", "Sexal", "Plural"}},
    {{"1/11", "2/12", "Few", "Many"}},
    {{"Singular", "Plural", "Nullar"}},
    {{"Singular", "Paucal", "Greater Paucal", "Plural"}},
    {{"Singular", "Dual", "Trial", "Plural"}},
}};

struct Names {
    std::string_view language;
    int set;
};

// Sorted by language.
constexpr Names kNames[] = {
    {"aa", 0},    {"ab", 0},    {"af", 0},    {"am", 0},    {"ar", 1},    {"as", 0},    {"ay", 0},    {"az", 0},
    {"ba", 0},    {"be", 2},    {"bg", 0},    {"bn", 0},    {"br", 0},    {"bs", 2},    {"ca", 0},    {"co", 0},
    {"cs", 3},    {"cy", 4},    {"da", 0},    {"de", 0},    {"dv", 2},    {"el", 0},    {"en", 0},    {"eo", 0},
    {"es", 0},    {"et", 0},    {"eu", 0},    {"fi", 0},    {"fil", 0},   {"fo", 0},    {"fr", 0},    {"fur", 0},
    {"fy", 0},    {"ga", 2},    {"gd", 5},    {"gl", 0},    {"gu", 0},    {"gv", 2},    {"ha", 0},    {"he", 0},
    {"hi", 0},    {"hr", 2},    {"hy", 0},    {"ia", 0},    {"ie", 0},    {"ik", 2},    {"is", 0},    {"it", 0},
    {"iu", 2},    {"ka", 0},    {"kk", 0},    {"kl", 0},    {"km", 0},    {"kn", 0},    {"ks", 0},    {"ku", 0},
    {"kw", 0},    {"ky", 0},    {"la", 0},    {"lb", 0},    {"lg", 0},    {"ln", 0},    {"lo", 0},    {"lt", 3},
    {"lv", 6},    {"mg", 0},    {"mi", 2},    {"mk", 2},    {"ml", 0},    {"mn", 0},    {"mr", 0},    {"mt", 7},
    {"nb", 0},    {"ne", 0},    {"nl", 0},    {"nn", 0},    {"nso", 0},   {"oc", 0},    {"or", 0},    {"pa", 0},
    {"pl", 3},    {"ps", 0},    {"pt", 0},    {"pt_AO", 0}, {"pt_CH", 0}, {"pt_CV", 0}, {"pt_GQ", 0}, {"pt_GW", 0},
    {"pt_LU", 0}, {"pt_MO", 0}, {"pt_MZ", 0}, {"pt_PT", 0}, {"pt_ST", 0}, {"pt_TL", 0}, {"qu", 0},    {"rm", 0},
    {"rn", 0},    {"ro", 3},    {"ru", 2},    {"rw", 0},    {"sa", 2},    {"sd", 0},    {"se", 2},    {"si", 0},
    {"sk", 3},    {"sl", 8},    {"sm", 2},    {"sn", 0},    {"so", 0},    {"sq", 0},    {"sr", 2},    {"ss", 0},
    {"st", 0},    {"sv", 0},    {"sw", 0},    {"ta", 0},    {"te", 0},    {"tg", 0},    {"ti", 0},    {"tk", 0},
    {"tn", 0},    {"to", 0},    {"ts", 0},    {"ug", 0},    {"uk", 2},    {"ur", 0},    {"uz", 0},    {"vo", 0},
    {"wa", 0},    {"wo", 0},    {"xh", 0},    {"yi", 0},    {"zu", 0},
};

} // namespace

QStringList numerusFormNames(const QString &language) {
    QByteArray name = language.toUtf8();
    name.replace('-', '_');
    const auto find = [](const QByteArray &key) -> const Names * {
        const std::string_view k(key.constData(), static_cast<std::size_t>(key.size()));
        const auto it = std::lower_bound(std::begin(kNames), std::end(kNames), k,
                                         [](const Names &n, std::string_view v) { return n.language < v; });
        return it != std::end(kNames) && it->language == k ? it : nullptr;
    };
    const Names *n = find(name);
    if (!n && name.contains('_'))
        n = find(name.left(name.indexOf('_')));
    QStringList names;
    if (n)
        for (const char *form : kSets.at(static_cast<std::size_t>(n->set)))
            if (form)
                names.append(QString::fromUtf8(form));
    return names;
}

} // namespace NtLinguist
