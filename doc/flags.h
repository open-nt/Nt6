// MIT License - see LICENSE
//
// Overview page about Nt Flags for the NDoc documentation. This file holds only a documentation
// comment and is not part of the library. The images in doc/images/flags are written by
// tests/test_flags.cpp (run it with NT_UPDATE_DOC_IMAGES=1), which also checks they are current.

/*!
    \page nt-flags.html
    \title Using Nt Flags
    \brief How to draw the flag of a country as an image, SVG or with QPainter.

    Nt Flags draws national flags. Qt has no flag module; QCountryFlag is an Nt addition in the
    style of the Qt value classes. The module needs Nt Core and Nt GUI:

    \code
    find_package(Nt6 REQUIRED COMPONENTS Flags)
    target_link_libraries(picker PRIVATE Nt::Flags)
    \endcode

    \section1 Drawing a Flag

    Look a flag up by its ISO 3166-1 alpha-2 or alpha-3 code, or by QLocale::Territory, and draw
    it:

    \code
    QCountryFlag flag("NO");
    QImage icon = flag.toImage(32);              // 44 x 32 pixels, the official 11:8
    QByteArray svg = flag.toSvg();               // scales freely

    QComboBox box;
    for (const QString &code : QCountryFlag::availableIsoCodes()) {
        QCountryFlag f(code);
        box.addItem(QIcon(QPixmap::fromImage(f.toImage(16))), f.name(), code);
    }
    \endcode

    A flag is drawn in one of two ways. Some are a few lines of code that lay out stripes, crosses,
    triangles, discs, stars and crescents in the units of the country's construction sheet. The
    rest, including every flag with an emblem such as Mexico's coat of arms or India's Ashoka
    Chakra, are public-domain SVG files from Wikimedia Commons, kept unchanged in
    \c third_party/flag-emblems of the source tree with their source, version and the reason they
    are in the public domain. Either way every size is drawn sharp and the three outputs agree, and
    no flag is approximated: a flag Nt Flags has no accurate source for is not available.

    National flags and coats of arms may be protected by laws that restrict how they are used,
    independently of copyright; drawing a flag with Nt Flags does not change what a program may do
    with it.

    The flag of the European Union is available as \c{QCountryFlag("EU")}: \c EU is
    exceptionally reserved in ISO 3166-1, and has no alpha-3 code.

    \section1 Available Flags

    The images below are written by the Nt Flags test suite, which fails if one no longer matches
    what QCountryFlag draws. Each is followed by the country, its ISO codes and the proportions
    of its flag, width to height.

    \image flags/ad.svg The flag of Andorra

    Andorra: \c AD, \c AND, 10:7. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ae.svg The flag of United Arab Emirates

    United Arab Emirates: \c AE, \c ARE, 2:1.

    \image flags/ag.svg The flag of Antigua and Barbuda

    Antigua and Barbuda: \c AG, \c ATG, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ai.svg The flag of Anguilla

    Anguilla: \c AI, \c AIA, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/al.svg The flag of Albania

    Albania: \c AL, \c ALB, 7:5. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/am.svg The flag of Armenia

    Armenia: \c AM, \c ARM, 2:1.

    \image flags/ao.svg The flag of Angola

    Angola: \c AO, \c AGO, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ar.svg The flag of Argentina

    Argentina: \c AR, \c ARG, 8:5. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/as.svg The flag of American Samoa

    American Samoa: \c AS, \c ASM, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/at.svg The flag of Austria

    Austria: \c AT, \c AUT, 3:2.

    \image flags/au.svg The flag of Australia

    Australia: \c AU, \c AUS, 2:1.

    \image flags/aw.svg The flag of Aruba

    Aruba: \c AW, \c ABW, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ax.svg The flag of Åland Islands

    Åland Islands: \c AX, \c ALA, 26:17.

    \image flags/az.svg The flag of Azerbaijan

    Azerbaijan: \c AZ, \c AZE, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ba.svg The flag of Bosnia and Herzegovina

    Bosnia and Herzegovina: \c BA, \c BIH, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bb.svg The flag of Barbados

    Barbados: \c BB, \c BRB, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bd.svg The flag of Bangladesh

    Bangladesh: \c BD, \c BGD, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/be.svg The flag of Belgium

    Belgium: \c BE, \c BEL, 15:13.

    \image flags/bf.svg The flag of Burkina Faso

    Burkina Faso: \c BF, \c BFA, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bg.svg The flag of Bulgaria

    Bulgaria: \c BG, \c BGR, 5:3.

    \image flags/bh.svg The flag of Bahrain

    Bahrain: \c BH, \c BHR, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bi.svg The flag of Burundi

    Burundi: \c BI, \c BDI, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bj.svg The flag of Benin

    Benin: \c BJ, \c BEN, 3:2.

    \image flags/bm.svg The flag of Bermuda

    Bermuda: \c BM, \c BMU, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bn.svg The flag of Brunei

    Brunei: \c BN, \c BRN, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bo.svg The flag of Bolivia

    Bolivia: \c BO, \c BOL, 22:15.

    \image flags/br.svg The flag of Brazil

    Brazil: \c BR, \c BRA, 10:7. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bs.svg The flag of Bahamas

    Bahamas: \c BS, \c BHS, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bt.svg The flag of Bhutan

    Bhutan: \c BT, \c BTN, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bw.svg The flag of Botswana

    Botswana: \c BW, \c BWA, 3:2.

    \image flags/by.svg The flag of Belarus

    Belarus: \c BY, \c BLR, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/bz.svg The flag of Belize

    Belize: \c BZ, \c BLZ, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ca.svg The flag of Canada

    Canada: \c CA, \c CAN, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cd.svg The flag of Democratic Republic of the Congo

    Democratic Republic of the Congo: \c CD, \c COD, 4:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cf.svg The flag of Central African Republic

    Central African Republic: \c CF, \c CAF, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cg.svg The flag of Republic of the Congo

    Republic of the Congo: \c CG, \c COG, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ch.svg The flag of Switzerland

    Switzerland: \c CH, \c CHE, 1:1.

    \image flags/ci.svg The flag of Côte d'Ivoire

    Côte d'Ivoire: \c CI, \c CIV, 3:2.

    \image flags/ck.svg The flag of Cook Islands

    Cook Islands: \c CK, \c COK, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cl.svg The flag of Chile

    Chile: \c CL, \c CHL, 3:2.

    \image flags/cm.svg The flag of Cameroon

    Cameroon: \c CM, \c CMR, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cn.svg The flag of China

    China: \c CN, \c CHN, 3:2.

    \image flags/co.svg The flag of Colombia

    Colombia: \c CO, \c COL, 3:2.

    \image flags/cr.svg The flag of Costa Rica

    Costa Rica: \c CR, \c CRI, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cu.svg The flag of Cuba

    Cuba: \c CU, \c CUB, 2:1.

    \image flags/cv.svg The flag of Cabo Verde

    Cabo Verde: \c CV, \c CPV, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cw.svg The flag of Curaçao

    Curaçao: \c CW, \c CUW, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cy.svg The flag of Cyprus

    Cyprus: \c CY, \c CYP, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/cz.svg The flag of Czechia

    Czechia: \c CZ, \c CZE, 3:2.

    \image flags/de.svg The flag of Germany

    Germany: \c DE, \c DEU, 5:3.

    \image flags/dj.svg The flag of Djibouti

    Djibouti: \c DJ, \c DJI, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/dk.svg The flag of Denmark

    Denmark: \c DK, \c DNK, 37:28.

    \image flags/dm.svg The flag of Dominica

    Dominica: \c DM, \c DMA, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/do.svg The flag of Dominican Republic

    Dominican Republic: \c DO, \c DOM, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/dz.svg The flag of Algeria

    Algeria: \c DZ, \c DZA, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ec.svg The flag of Ecuador

    Ecuador: \c EC, \c ECU, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ee.svg The flag of Estonia

    Estonia: \c EE, \c EST, 11:7.

    \image flags/eg.svg The flag of Egypt

    Egypt: \c EG, \c EGY, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/er.svg The flag of Eritrea

    Eritrea: \c ER, \c ERI, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/es.svg The flag of Spain

    Spain: \c ES, \c ESP, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/et.svg The flag of Ethiopia

    Ethiopia: \c ET, \c ETH, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/eu.svg The flag of European Union

    European Union: \c EU, 3:2.

    \image flags/fi.svg The flag of Finland

    Finland: \c FI, \c FIN, 18:11.

    \image flags/fj.svg The flag of Fiji

    Fiji: \c FJ, \c FJI, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/fk.svg The flag of Falkland Islands

    Falkland Islands: \c FK, \c FLK, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/fm.svg The flag of Micronesia

    Micronesia: \c FM, \c FSM, 19:10. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/fo.svg The flag of Faroe Islands

    Faroe Islands: \c FO, \c FRO, 11:8.

    \image flags/fr.svg The flag of France

    France: \c FR, \c FRA, 3:2.

    \image flags/ga.svg The flag of Gabon

    Gabon: \c GA, \c GAB, 4:3.

    \image flags/gb.svg The flag of United Kingdom

    United Kingdom: \c GB, \c GBR, 2:1.

    \image flags/gd.svg The flag of Grenada

    Grenada: \c GD, \c GRD, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ge.svg The flag of Georgia

    Georgia: \c GE, \c GEO, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gg.svg The flag of Guernsey

    Guernsey: \c GG, \c GGY, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gh.svg The flag of Ghana

    Ghana: \c GH, \c GHA, 3:2.

    \image flags/gi.svg The flag of Gibraltar

    Gibraltar: \c GI, \c GIB, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gl.svg The flag of Greenland

    Greenland: \c GL, \c GRL, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gm.svg The flag of Gambia

    Gambia: \c GM, \c GMB, 3:2.

    \image flags/gn.svg The flag of Guinea

    Guinea: \c GN, \c GIN, 3:2.

    \image flags/gq.svg The flag of Equatorial Guinea

    Equatorial Guinea: \c GQ, \c GNQ, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gr.svg The flag of Greece

    Greece: \c GR, \c GRC, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gs.svg The flag of South Georgia and the South Sandwich Islands

    South Georgia and the South Sandwich Islands: \c GS, \c SGS, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gt.svg The flag of Guatemala

    Guatemala: \c GT, \c GTM, 8:5. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gu.svg The flag of Guam

    Guam: \c GU, \c GUM, 41:22. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gw.svg The flag of Guinea-Bissau

    Guinea-Bissau: \c GW, \c GNB, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gy.svg The flag of Guyana

    Guyana: \c GY, \c GUY, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/hk.svg The flag of Hong Kong

    Hong Kong: \c HK, \c HKG, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/hn.svg The flag of Honduras

    Honduras: \c HN, \c HND, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/hr.svg The flag of Croatia

    Croatia: \c HR, \c HRV, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ht.svg The flag of Haiti

    Haiti: \c HT, \c HTI, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/hu.svg The flag of Hungary

    Hungary: \c HU, \c HUN, 2:1.

    \image flags/id.svg The flag of Indonesia

    Indonesia: \c ID, \c IDN, 3:2.

    \image flags/ie.svg The flag of Ireland

    Ireland: \c IE, \c IRL, 2:1.

    \image flags/il.svg The flag of Israel

    Israel: \c IL, \c ISR, 11:8. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/im.svg The flag of Isle of Man

    Isle of Man: \c IM, \c IMN, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/in.svg The flag of India

    India: \c IN, \c IND, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/io.svg The flag of British Indian Ocean Territory

    British Indian Ocean Territory: \c IO, \c IOT, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/iq.svg The flag of Iraq

    Iraq: \c IQ, \c IRQ, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ir.svg The flag of Iran

    Iran: \c IR, \c IRN, 7:4. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/is.svg The flag of Iceland

    Iceland: \c IS, \c ISL, 25:18.

    \image flags/it.svg The flag of Italy

    Italy: \c IT, \c ITA, 3:2.

    \image flags/je.svg The flag of Jersey

    Jersey: \c JE, \c JEY, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/jm.svg The flag of Jamaica

    Jamaica: \c JM, \c JAM, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/jo.svg The flag of Jordan

    Jordan: \c JO, \c JOR, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/jp.svg The flag of Japan

    Japan: \c JP, \c JPN, 3:2.

    \image flags/ke.svg The flag of Kenya

    Kenya: \c KE, \c KEN, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/kg.svg The flag of Kyrgyzstan

    Kyrgyzstan: \c KG, \c KGZ, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/kh.svg The flag of Cambodia

    Cambodia: \c KH, \c KHM, 25:16. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ki.svg The flag of Kiribati

    Kiribati: \c KI, \c KIR, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/km.svg The flag of Comoros

    Comoros: \c KM, \c COM, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/kn.svg The flag of Saint Kitts and Nevis

    Saint Kitts and Nevis: \c KN, \c KNA, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/kp.svg The flag of North Korea

    North Korea: \c KP, \c PRK, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/kr.svg The flag of South Korea

    South Korea: \c KR, \c KOR, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/kw.svg The flag of Kuwait

    Kuwait: \c KW, \c KWT, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ky.svg The flag of Cayman Islands

    Cayman Islands: \c KY, \c CYM, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/kz.svg The flag of Kazakhstan

    Kazakhstan: \c KZ, \c KAZ, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/la.svg The flag of Laos

    Laos: \c LA, \c LAO, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/lb.svg The flag of Lebanon

    Lebanon: \c LB, \c LBN, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/lc.svg The flag of Saint Lucia

    Saint Lucia: \c LC, \c LCA, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/li.svg The flag of Liechtenstein

    Liechtenstein: \c LI, \c LIE, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/lk.svg The flag of Sri Lanka

    Sri Lanka: \c LK, \c LKA, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/lr.svg The flag of Liberia

    Liberia: \c LR, \c LBR, 19:10. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ls.svg The flag of Lesotho

    Lesotho: \c LS, \c LSO, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/lt.svg The flag of Lithuania

    Lithuania: \c LT, \c LTU, 5:3.

    \image flags/lu.svg The flag of Luxembourg

    Luxembourg: \c LU, \c LUX, 5:3.

    \image flags/lv.svg The flag of Latvia

    Latvia: \c LV, \c LVA, 2:1.

    \image flags/ly.svg The flag of Libya

    Libya: \c LY, \c LBY, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ma.svg The flag of Morocco

    Morocco: \c MA, \c MAR, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mc.svg The flag of Monaco

    Monaco: \c MC, \c MCO, 5:4.

    \image flags/md.svg The flag of Moldova

    Moldova: \c MD, \c MDA, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/me.svg The flag of Montenegro

    Montenegro: \c ME, \c MNE, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mg.svg The flag of Madagascar

    Madagascar: \c MG, \c MDG, 3:2.

    \image flags/mh.svg The flag of Marshall Islands

    Marshall Islands: \c MH, \c MHL, 19:10. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mk.svg The flag of North Macedonia

    North Macedonia: \c MK, \c MKD, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ml.svg The flag of Mali

    Mali: \c ML, \c MLI, 3:2.

    \image flags/mm.svg The flag of Myanmar

    Myanmar: \c MM, \c MMR, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mn.svg The flag of Mongolia

    Mongolia: \c MN, \c MNG, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mo.svg The flag of Macao

    Macao: \c MO, \c MAC, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mp.svg The flag of Northern Mariana Islands

    Northern Mariana Islands: \c MP, \c MNP, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mr.svg The flag of Mauritania

    Mauritania: \c MR, \c MRT, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ms.svg The flag of Montserrat

    Montserrat: \c MS, \c MSR, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mt.svg The flag of Malta

    Malta: \c MT, \c MLT, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mu.svg The flag of Mauritius

    Mauritius: \c MU, \c MUS, 3:2.

    \image flags/mv.svg The flag of Maldives

    Maldives: \c MV, \c MDV, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mw.svg The flag of Malawi

    Malawi: \c MW, \c MWI, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mx.svg The flag of Mexico

    Mexico: \c MX, \c MEX, 7:4. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/my.svg The flag of Malaysia

    Malaysia: \c MY, \c MYS, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/mz.svg The flag of Mozambique

    Mozambique: \c MZ, \c MOZ, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/na.svg The flag of Namibia

    Namibia: \c NA, \c NAM, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ne.svg The flag of Niger

    Niger: \c NE, \c NER, 7:6. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/nf.svg The flag of Norfolk Island

    Norfolk Island: \c NF, \c NFK, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ng.svg The flag of Nigeria

    Nigeria: \c NG, \c NGA, 2:1.

    \image flags/ni.svg The flag of Nicaragua

    Nicaragua: \c NI, \c NIC, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/nl.svg The flag of Netherlands

    Netherlands: \c NL, \c NLD, 3:2.

    \image flags/no.svg The flag of Norway

    Norway: \c NO, \c NOR, 11:8.

    \image flags/np.svg The flag of Nepal

    Nepal: \c NP, \c NPL, 242:295. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/nr.svg The flag of Nauru

    Nauru: \c NR, \c NRU, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/nu.svg The flag of Niue

    Niue: \c NU, \c NIU, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/nz.svg The flag of New Zealand

    New Zealand: \c NZ, \c NZL, 2:1.

    \image flags/pa.svg The flag of Panama

    Panama: \c PA, \c PAN, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/pe.svg The flag of Peru

    Peru: \c PE, \c PER, 3:2.

    \image flags/pf.svg The flag of French Polynesia

    French Polynesia: \c PF, \c PYF, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/pg.svg The flag of Papua New Guinea

    Papua New Guinea: \c PG, \c PNG, 4:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ph.svg The flag of Philippines

    Philippines: \c PH, \c PHL, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/pk.svg The flag of Pakistan

    Pakistan: \c PK, \c PAK, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/pl.svg The flag of Poland

    Poland: \c PL, \c POL, 8:5.

    \image flags/pn.svg The flag of Pitcairn Islands

    Pitcairn Islands: \c PN, \c PCN, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/pr.svg The flag of Puerto Rico

    Puerto Rico: \c PR, \c PRI, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ps.svg The flag of Palestine

    Palestine: \c PS, \c PSE, 2:1.

    \image flags/pt.svg The flag of Portugal

    Portugal: \c PT, \c PRT, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/pw.svg The flag of Palau

    Palau: \c PW, \c PLW, 8:5. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/py.svg The flag of Paraguay

    Paraguay: \c PY, \c PRY, 20:11. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/qa.svg The flag of Qatar

    Qatar: \c QA, \c QAT, 28:11. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ro.svg The flag of Romania

    Romania: \c RO, \c ROU, 3:2.

    \image flags/rs.svg The flag of Serbia

    Serbia: \c RS, \c SRB, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ru.svg The flag of Russia

    Russia: \c RU, \c RUS, 3:2.

    \image flags/rw.svg The flag of Rwanda

    Rwanda: \c RW, \c RWA, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sa.svg The flag of Saudi Arabia

    Saudi Arabia: \c SA, \c SAU, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sb.svg The flag of Solomon Islands

    Solomon Islands: \c SB, \c SLB, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sc.svg The flag of Seychelles

    Seychelles: \c SC, \c SYC, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sd.svg The flag of Sudan

    Sudan: \c SD, \c SDN, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/se.svg The flag of Sweden

    Sweden: \c SE, \c SWE, 8:5.

    \image flags/sg.svg The flag of Singapore

    Singapore: \c SG, \c SGP, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sh.svg The flag of Saint Helena, Ascension and Tristan da Cunha

    Saint Helena, Ascension and Tristan da Cunha: \c SH, \c SHN, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/si.svg The flag of Slovenia

    Slovenia: \c SI, \c SVN, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sk.svg The flag of Slovakia

    Slovakia: \c SK, \c SVK, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sl.svg The flag of Sierra Leone

    Sierra Leone: \c SL, \c SLE, 3:2.

    \image flags/sm.svg The flag of San Marino

    San Marino: \c SM, \c SMR, 4:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sn.svg The flag of Senegal

    Senegal: \c SN, \c SEN, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/so.svg The flag of Somalia

    Somalia: \c SO, \c SOM, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sr.svg The flag of Suriname

    Suriname: \c SR, \c SUR, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ss.svg The flag of South Sudan

    South Sudan: \c SS, \c SSD, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/st.svg The flag of São Tomé and Príncipe

    São Tomé and Príncipe: \c ST, \c STP, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sv.svg The flag of El Salvador

    El Salvador: \c SV, \c SLV, 335:189. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sx.svg The flag of Sint Maarten

    Sint Maarten: \c SX, \c SXM, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sy.svg The flag of Syria

    Syria: \c SY, \c SYR, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/sz.svg The flag of Eswatini

    Eswatini: \c SZ, \c SWZ, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tc.svg The flag of Turks and Caicos Islands

    Turks and Caicos Islands: \c TC, \c TCA, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/td.svg The flag of Chad

    Chad: \c TD, \c TCD, 3:2.

    \image flags/tf.svg The flag of French Southern Territories

    French Southern Territories: \c TF, \c ATF, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tg.svg The flag of Togo

    Togo: \c TG, \c TGO, 101127:62500. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/th.svg The flag of Thailand

    Thailand: \c TH, \c THA, 3:2.

    \image flags/tj.svg The flag of Tajikistan

    Tajikistan: \c TJ, \c TJK, 82677:41338. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tk.svg The flag of Tokelau

    Tokelau: \c TK, \c TKL, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tl.svg The flag of Timor-Leste

    Timor-Leste: \c TL, \c TLS, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tm.svg The flag of Turkmenistan

    Turkmenistan: \c TM, \c TKM, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tn.svg The flag of Tunisia

    Tunisia: \c TN, \c TUN, 3:2.

    \image flags/to.svg The flag of Tonga

    Tonga: \c TO, \c TON, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tr.svg The flag of Türkiye

    Türkiye: \c TR, \c TUR, 3:2.

    \image flags/tt.svg The flag of Trinidad and Tobago

    Trinidad and Tobago: \c TT, \c TTO, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tv.svg The flag of Tuvalu

    Tuvalu: \c TV, \c TUV, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tw.svg The flag of Taiwan

    Taiwan: \c TW, \c TWN, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/tz.svg The flag of Tanzania

    Tanzania: \c TZ, \c TZA, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ua.svg The flag of Ukraine

    Ukraine: \c UA, \c UKR, 3:2.

    \image flags/ug.svg The flag of Uganda

    Uganda: \c UG, \c UGA, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/us.svg The flag of United States

    United States: \c US, \c USA, 19:10.

    \image flags/uy.svg The flag of Uruguay

    Uruguay: \c UY, \c URY, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/uz.svg The flag of Uzbekistan

    Uzbekistan: \c UZ, \c UZB, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/va.svg The flag of Vatican City

    Vatican City: \c VA, \c VAT, 1:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/vc.svg The flag of Saint Vincent and the Grenadines

    Saint Vincent and the Grenadines: \c VC, \c VCT, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ve.svg The flag of Venezuela

    Venezuela: \c VE, \c VEN, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/vg.svg The flag of British Virgin Islands

    British Virgin Islands: \c VG, \c VGB, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/vi.svg The flag of United States Virgin Islands

    United States Virgin Islands: \c VI, \c VIR, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/vn.svg The flag of Vietnam

    Vietnam: \c VN, \c VNM, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/vu.svg The flag of Vanuatu

    Vanuatu: \c VU, \c VUT, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ws.svg The flag of Samoa

    Samoa: \c WS, \c WSM, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/ye.svg The flag of Yemen

    Yemen: \c YE, \c YEM, 3:2.

    \image flags/za.svg The flag of South Africa

    South Africa: \c ZA, \c ZAF, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/zm.svg The flag of Zambia

    Zambia: \c ZM, \c ZMB, 3:2. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/zw.svg The flag of Zimbabwe

    Zimbabwe: \c ZW, \c ZWE, 2:1. Drawn from public-domain artwork from Wikimedia Commons.

    \section1 Territories

    The other territories have flags of their own, listed above. These fly the flag of the country
    they belong to as their official flag, so they have that flag; \l{QCountryFlag::flagIsoCode()}{flagIsoCode()} names the country:

    \list
        \li Saint Barthélemy (\c BL): France
        \li Caribbean Netherlands (\c BQ): Netherlands
        \li Bouvet Island (\c BV): Norway
        \li Cocos (Keeling) Islands (\c CC): Australia
        \li Christmas Island (\c CX): Australia
        \li French Guiana (\c GF): France
        \li Guadeloupe (\c GP): France
        \li Heard Island and McDonald Islands (\c HM): Australia
        \li Saint Martin (\c MF): France
        \li Martinique (\c MQ): France
        \li New Caledonia (\c NC): France
        \li Saint Pierre and Miquelon (\c PM): France
        \li Réunion (\c RE): France
        \li Svalbard and Jan Mayen (\c SJ): Norway
        \li United States Minor Outlying Islands (\c UM): United States
        \li Wallis and Futuna (\c WF): France
        \li Mayotte (\c YT): France
    \endlist

    \section1 Other Official Flags

    Some countries have official flags besides the national one. QCountryFlag::variants() lists
    their names, and the constructor takes the name after the country code:

    \code
    for (const QString &variant : QCountryFlag::variants(u"AU"))
        QCountryFlag("AU", variant).toImage(32).save(variant + QStringLiteral(".png"));
    \endcode

    \image flags/au-aboriginal.svg The Australian Aboriginal Flag

    Australian Aboriginal Flag: \c{QCountryFlag("AU", u"aboriginal")}, 3:2. Its copyright has
    been held by the Commonwealth of Australia since 2022, which lets anyone reproduce it free of
    charge, provided it is shown with respect.

    \sa QCountryFlag
*/
