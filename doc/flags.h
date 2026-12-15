// MIT License - see LICENSE
//
// Overview page about Nt Flags for the NDoc documentation. This file holds only a documentation
// comment and is not part of the library. The images in doc/images/flags are written by
// tests/test_flags.cpp (run it with NT_UPDATE_DOC_IMAGES=1), which also checks they are current.

/*!
    \page nt-flags.html
    \title Using Nt Flags
    \ingroup guides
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
    Chakra, are SVG files from Wikimedia Commons, all but one in the public domain, kept
    unchanged in \c third_party/flag-emblems of the source tree with their source, version and
    licence status. Either way every size is drawn sharp and the three outputs agree, and
    no flag is approximated: a flag Nt Flags has no accurate source for is not available.

    Three entries of ISO 3166-1 have no flag in Nt Flags. Antarctica (\c AQ) has no official flag.
    Afghanistan (\c AF) and Western Sahara (\c EH) have flags whose status is disputed, and Nt
    Flags does not choose between the parties.

    The flag of Oman (\c OM) is the one file that is not in the public domain: it is under the
    Open Government Licence - Oman 1.0, which asks that the source be acknowledged and grants no
    right to use official government emblems, such as the national emblem on the flag. A program
    that draws it should show this acknowledgement:

    \code
    Flag of Oman: vectorised by Wikimedia Commons contributors from Royal Decrees of the Sultanate
    of Oman. Licensed under the Open Government Licence - Oman 1.0,
    https://www.oman.om/en/home-footer-level/faq/open-government-licence-oman
    \endcode

    National flags and coats of arms may be protected by laws that restrict how they are used,
    independently of copyright; drawing a flag with Nt Flags does not change what a program may do
    with it.

    The flag of the European Union is available as \c{QCountryFlag("EU")}: \c EU is
    exceptionally reserved in ISO 3166-1, and has no alpha-3 code.

    \section1 Supported Flags

    Every flag QCountryFlag draws, by code: the countries and territories of ISO 3166-1, the
    European Union, the subdivisions by ISO 3166-2 code and, last, the Australian Aboriginal Flag
    (\c{QCountryFlag("AU", u"aboriginal")}). A territory that flies the flag of the country it
    belongs to shows that flag. The images are written by the Nt Flags test suite, which fails if
    one no longer matches what QCountryFlag draws. Flags marked with an asterisk are constructed
    from their official specification; the others are drawn from Wikimedia Commons files.

    \table
    \row
        \li \inlineimage flags/ad.svg {The flag of Andorra} \br \c AD \br Andorra
        \li \inlineimage flags/ae.svg {The flag of United Arab Emirates} \br \c AE * \br United Arab Emirates
        \li \inlineimage flags/ag.svg {The flag of Antigua and Barbuda} \br \c AG \br Antigua and Barbuda
        \li \inlineimage flags/ai.svg {The flag of Anguilla} \br \c AI \br Anguilla
        \li \inlineimage flags/al.svg {The flag of Albania} \br \c AL \br Albania
        \li \inlineimage flags/am.svg {The flag of Armenia} \br \c AM * \br Armenia
    \row
        \li \inlineimage flags/ao.svg {The flag of Angola} \br \c AO \br Angola
        \li \inlineimage flags/ar.svg {The flag of Argentina} \br \c AR \br Argentina
        \li \inlineimage flags/as.svg {The flag of American Samoa} \br \c AS \br American Samoa
        \li \inlineimage flags/at.svg {The flag of Austria} \br \c AT * \br Austria
        \li \inlineimage flags/au.svg {The flag of Australia} \br \c AU * \br Australia
        \li \inlineimage flags/aw.svg {The flag of Aruba} \br \c AW \br Aruba
    \row
        \li \inlineimage flags/ax.svg {The flag of Åland Islands} \br \c AX * \br Åland Islands
        \li \inlineimage flags/az.svg {The flag of Azerbaijan} \br \c AZ \br Azerbaijan
        \li \inlineimage flags/ba.svg {The flag of Bosnia and Herzegovina} \br \c BA \br Bosnia and Herzegovina
        \li \inlineimage flags/bb.svg {The flag of Barbados} \br \c BB \br Barbados
        \li \inlineimage flags/bd.svg {The flag of Bangladesh} \br \c BD \br Bangladesh
        \li \inlineimage flags/be.svg {The flag of Belgium} \br \c BE * \br Belgium
    \row
        \li \inlineimage flags/bf.svg {The flag of Burkina Faso} \br \c BF \br Burkina Faso
        \li \inlineimage flags/bg.svg {The flag of Bulgaria} \br \c BG * \br Bulgaria
        \li \inlineimage flags/bh.svg {The flag of Bahrain} \br \c BH \br Bahrain
        \li \inlineimage flags/bi.svg {The flag of Burundi} \br \c BI \br Burundi
        \li \inlineimage flags/bj.svg {The flag of Benin} \br \c BJ * \br Benin
        \li \inlineimage flags/fr.svg {The flag of Saint Barthélemy} \br \c BL * \br Saint Barthélemy
    \row
        \li \inlineimage flags/bm.svg {The flag of Bermuda} \br \c BM \br Bermuda
        \li \inlineimage flags/bn.svg {The flag of Brunei} \br \c BN \br Brunei
        \li \inlineimage flags/bo.svg {The flag of Bolivia} \br \c BO * \br Bolivia
        \li \inlineimage flags/nl.svg {The flag of Caribbean Netherlands} \br \c BQ * \br Caribbean Netherlands
        \li \inlineimage flags/br.svg {The flag of Brazil} \br \c BR \br Brazil
        \li \inlineimage flags/bs.svg {The flag of Bahamas} \br \c BS \br Bahamas
    \row
        \li \inlineimage flags/bt.svg {The flag of Bhutan} \br \c BT \br Bhutan
        \li \inlineimage flags/no.svg {The flag of Bouvet Island} \br \c BV * \br Bouvet Island
        \li \inlineimage flags/bw.svg {The flag of Botswana} \br \c BW * \br Botswana
        \li \inlineimage flags/by.svg {The flag of Belarus} \br \c BY \br Belarus
        \li \inlineimage flags/bz.svg {The flag of Belize} \br \c BZ \br Belize
        \li \inlineimage flags/ca.svg {The flag of Canada} \br \c CA \br Canada
    \row
        \li \inlineimage flags/au.svg {The flag of Cocos (Keeling) Islands} \br \c CC * \br Cocos (Keeling) Islands
        \li \inlineimage flags/cd.svg {The flag of Democratic Republic of the Congo} \br \c CD \br Democratic Republic of the Congo
        \li \inlineimage flags/cf.svg {The flag of Central African Republic} \br \c CF \br Central African Republic
        \li \inlineimage flags/cg.svg {The flag of Republic of the Congo} \br \c CG \br Republic of the Congo
        \li \inlineimage flags/ch.svg {The flag of Switzerland} \br \c CH * \br Switzerland
        \li \inlineimage flags/ci.svg {The flag of Côte d'Ivoire} \br \c CI * \br Côte d'Ivoire
    \row
        \li \inlineimage flags/ck.svg {The flag of Cook Islands} \br \c CK \br Cook Islands
        \li \inlineimage flags/cl.svg {The flag of Chile} \br \c CL * \br Chile
        \li \inlineimage flags/cm.svg {The flag of Cameroon} \br \c CM \br Cameroon
        \li \inlineimage flags/cn.svg {The flag of China} \br \c CN * \br China
        \li \inlineimage flags/co.svg {The flag of Colombia} \br \c CO * \br Colombia
        \li \inlineimage flags/cr.svg {The flag of Costa Rica} \br \c CR \br Costa Rica
    \row
        \li \inlineimage flags/cu.svg {The flag of Cuba} \br \c CU * \br Cuba
        \li \inlineimage flags/cv.svg {The flag of Cabo Verde} \br \c CV \br Cabo Verde
        \li \inlineimage flags/cw.svg {The flag of Curaçao} \br \c CW \br Curaçao
        \li \inlineimage flags/au.svg {The flag of Christmas Island} \br \c CX * \br Christmas Island
        \li \inlineimage flags/cy.svg {The flag of Cyprus} \br \c CY \br Cyprus
        \li \inlineimage flags/cz.svg {The flag of Czechia} \br \c CZ * \br Czechia
    \row
        \li \inlineimage flags/de.svg {The flag of Germany} \br \c DE * \br Germany
        \li \inlineimage flags/dj.svg {The flag of Djibouti} \br \c DJ \br Djibouti
        \li \inlineimage flags/dk.svg {The flag of Denmark} \br \c DK * \br Denmark
        \li \inlineimage flags/dm.svg {The flag of Dominica} \br \c DM \br Dominica
        \li \inlineimage flags/do.svg {The flag of Dominican Republic} \br \c DO \br Dominican Republic
        \li \inlineimage flags/dz.svg {The flag of Algeria} \br \c DZ \br Algeria
    \row
        \li \inlineimage flags/ec.svg {The flag of Ecuador} \br \c EC \br Ecuador
        \li \inlineimage flags/ee.svg {The flag of Estonia} \br \c EE * \br Estonia
        \li \inlineimage flags/eg.svg {The flag of Egypt} \br \c EG \br Egypt
        \li \inlineimage flags/er.svg {The flag of Eritrea} \br \c ER \br Eritrea
        \li \inlineimage flags/es.svg {The flag of Spain} \br \c ES \br Spain
        \li \inlineimage flags/et.svg {The flag of Ethiopia} \br \c ET \br Ethiopia
    \row
        \li \inlineimage flags/eu.svg {The flag of European Union} \br \c EU * \br European Union
        \li \inlineimage flags/fi.svg {The flag of Finland} \br \c FI * \br Finland
        \li \inlineimage flags/fj.svg {The flag of Fiji} \br \c FJ \br Fiji
        \li \inlineimage flags/fk.svg {The flag of Falkland Islands} \br \c FK \br Falkland Islands
        \li \inlineimage flags/fm.svg {The flag of Micronesia} \br \c FM \br Micronesia
        \li \inlineimage flags/fo.svg {The flag of Faroe Islands} \br \c FO * \br Faroe Islands
    \row
        \li \inlineimage flags/fr.svg {The flag of France} \br \c FR * \br France
        \li \inlineimage flags/ga.svg {The flag of Gabon} \br \c GA * \br Gabon
        \li \inlineimage flags/gb.svg {The flag of United Kingdom} \br \c GB * \br United Kingdom
        \li \inlineimage flags/gd.svg {The flag of Grenada} \br \c GD \br Grenada
        \li \inlineimage flags/ge.svg {The flag of Georgia} \br \c GE \br Georgia
        \li \inlineimage flags/fr.svg {The flag of French Guiana} \br \c GF * \br French Guiana
    \row
        \li \inlineimage flags/gg.svg {The flag of Guernsey} \br \c GG \br Guernsey
        \li \inlineimage flags/gh.svg {The flag of Ghana} \br \c GH * \br Ghana
        \li \inlineimage flags/gi.svg {The flag of Gibraltar} \br \c GI \br Gibraltar
        \li \inlineimage flags/gl.svg {The flag of Greenland} \br \c GL \br Greenland
        \li \inlineimage flags/gm.svg {The flag of Gambia} \br \c GM * \br Gambia
        \li \inlineimage flags/gn.svg {The flag of Guinea} \br \c GN * \br Guinea
    \row
        \li \inlineimage flags/fr.svg {The flag of Guadeloupe} \br \c GP * \br Guadeloupe
        \li \inlineimage flags/gq.svg {The flag of Equatorial Guinea} \br \c GQ \br Equatorial Guinea
        \li \inlineimage flags/gr.svg {The flag of Greece} \br \c GR \br Greece
        \li \inlineimage flags/gs.svg {The flag of South Georgia and the South Sandwich Islands} \br \c GS \br South Georgia and the South Sandwich Islands
        \li \inlineimage flags/gt.svg {The flag of Guatemala} \br \c GT \br Guatemala
        \li \inlineimage flags/gu.svg {The flag of Guam} \br \c GU \br Guam
    \row
        \li \inlineimage flags/gw.svg {The flag of Guinea-Bissau} \br \c GW \br Guinea-Bissau
        \li \inlineimage flags/gy.svg {The flag of Guyana} \br \c GY \br Guyana
        \li \inlineimage flags/hk.svg {The flag of Hong Kong} \br \c HK \br Hong Kong
        \li \inlineimage flags/au.svg {The flag of Heard Island and McDonald Islands} \br \c HM * \br Heard Island and McDonald Islands
        \li \inlineimage flags/hn.svg {The flag of Honduras} \br \c HN \br Honduras
        \li \inlineimage flags/hr.svg {The flag of Croatia} \br \c HR \br Croatia
    \row
        \li \inlineimage flags/ht.svg {The flag of Haiti} \br \c HT \br Haiti
        \li \inlineimage flags/hu.svg {The flag of Hungary} \br \c HU * \br Hungary
        \li \inlineimage flags/id.svg {The flag of Indonesia} \br \c ID * \br Indonesia
        \li \inlineimage flags/ie.svg {The flag of Ireland} \br \c IE * \br Ireland
        \li \inlineimage flags/il.svg {The flag of Israel} \br \c IL \br Israel
        \li \inlineimage flags/im.svg {The flag of Isle of Man} \br \c IM \br Isle of Man
    \row
        \li \inlineimage flags/in.svg {The flag of India} \br \c IN \br India
        \li \inlineimage flags/io.svg {The flag of British Indian Ocean Territory} \br \c IO \br British Indian Ocean Territory
        \li \inlineimage flags/iq.svg {The flag of Iraq} \br \c IQ \br Iraq
        \li \inlineimage flags/ir.svg {The flag of Iran} \br \c IR \br Iran
        \li \inlineimage flags/is.svg {The flag of Iceland} \br \c IS * \br Iceland
        \li \inlineimage flags/it.svg {The flag of Italy} \br \c IT * \br Italy
    \row
        \li \inlineimage flags/je.svg {The flag of Jersey} \br \c JE \br Jersey
        \li \inlineimage flags/jm.svg {The flag of Jamaica} \br \c JM \br Jamaica
        \li \inlineimage flags/jo.svg {The flag of Jordan} \br \c JO \br Jordan
        \li \inlineimage flags/jp.svg {The flag of Japan} \br \c JP * \br Japan
        \li \inlineimage flags/ke.svg {The flag of Kenya} \br \c KE \br Kenya
        \li \inlineimage flags/kg.svg {The flag of Kyrgyzstan} \br \c KG \br Kyrgyzstan
    \row
        \li \inlineimage flags/kh.svg {The flag of Cambodia} \br \c KH \br Cambodia
        \li \inlineimage flags/ki.svg {The flag of Kiribati} \br \c KI \br Kiribati
        \li \inlineimage flags/km.svg {The flag of Comoros} \br \c KM \br Comoros
        \li \inlineimage flags/kn.svg {The flag of Saint Kitts and Nevis} \br \c KN \br Saint Kitts and Nevis
        \li \inlineimage flags/kp.svg {The flag of North Korea} \br \c KP \br North Korea
        \li \inlineimage flags/kr.svg {The flag of South Korea} \br \c KR \br South Korea
    \row
        \li \inlineimage flags/kw.svg {The flag of Kuwait} \br \c KW \br Kuwait
        \li \inlineimage flags/ky.svg {The flag of Cayman Islands} \br \c KY \br Cayman Islands
        \li \inlineimage flags/kz.svg {The flag of Kazakhstan} \br \c KZ \br Kazakhstan
        \li \inlineimage flags/la.svg {The flag of Laos} \br \c LA \br Laos
        \li \inlineimage flags/lb.svg {The flag of Lebanon} \br \c LB \br Lebanon
        \li \inlineimage flags/lc.svg {The flag of Saint Lucia} \br \c LC \br Saint Lucia
    \row
        \li \inlineimage flags/li.svg {The flag of Liechtenstein} \br \c LI \br Liechtenstein
        \li \inlineimage flags/lk.svg {The flag of Sri Lanka} \br \c LK \br Sri Lanka
        \li \inlineimage flags/lr.svg {The flag of Liberia} \br \c LR \br Liberia
        \li \inlineimage flags/ls.svg {The flag of Lesotho} \br \c LS \br Lesotho
        \li \inlineimage flags/lt.svg {The flag of Lithuania} \br \c LT * \br Lithuania
        \li \inlineimage flags/lu.svg {The flag of Luxembourg} \br \c LU * \br Luxembourg
    \row
        \li \inlineimage flags/lv.svg {The flag of Latvia} \br \c LV * \br Latvia
        \li \inlineimage flags/ly.svg {The flag of Libya} \br \c LY \br Libya
        \li \inlineimage flags/ma.svg {The flag of Morocco} \br \c MA \br Morocco
        \li \inlineimage flags/mc.svg {The flag of Monaco} \br \c MC * \br Monaco
        \li \inlineimage flags/md.svg {The flag of Moldova} \br \c MD \br Moldova
        \li \inlineimage flags/me.svg {The flag of Montenegro} \br \c ME \br Montenegro
    \row
        \li \inlineimage flags/fr.svg {The flag of Saint Martin} \br \c MF * \br Saint Martin
        \li \inlineimage flags/mg.svg {The flag of Madagascar} \br \c MG * \br Madagascar
        \li \inlineimage flags/mh.svg {The flag of Marshall Islands} \br \c MH \br Marshall Islands
        \li \inlineimage flags/mk.svg {The flag of North Macedonia} \br \c MK \br North Macedonia
        \li \inlineimage flags/ml.svg {The flag of Mali} \br \c ML * \br Mali
        \li \inlineimage flags/mm.svg {The flag of Myanmar} \br \c MM \br Myanmar
    \row
        \li \inlineimage flags/mn.svg {The flag of Mongolia} \br \c MN \br Mongolia
        \li \inlineimage flags/mo.svg {The flag of Macao} \br \c MO \br Macao
        \li \inlineimage flags/mp.svg {The flag of Northern Mariana Islands} \br \c MP \br Northern Mariana Islands
        \li \inlineimage flags/fr.svg {The flag of Martinique} \br \c MQ * \br Martinique
        \li \inlineimage flags/mr.svg {The flag of Mauritania} \br \c MR \br Mauritania
        \li \inlineimage flags/ms.svg {The flag of Montserrat} \br \c MS \br Montserrat
    \row
        \li \inlineimage flags/mt.svg {The flag of Malta} \br \c MT \br Malta
        \li \inlineimage flags/mu.svg {The flag of Mauritius} \br \c MU * \br Mauritius
        \li \inlineimage flags/mv.svg {The flag of Maldives} \br \c MV \br Maldives
        \li \inlineimage flags/mw.svg {The flag of Malawi} \br \c MW \br Malawi
        \li \inlineimage flags/mx.svg {The flag of Mexico} \br \c MX \br Mexico
        \li \inlineimage flags/my.svg {The flag of Malaysia} \br \c MY \br Malaysia
    \row
        \li \inlineimage flags/mz.svg {The flag of Mozambique} \br \c MZ \br Mozambique
        \li \inlineimage flags/na.svg {The flag of Namibia} \br \c NA \br Namibia
        \li \inlineimage flags/fr.svg {The flag of New Caledonia} \br \c NC * \br New Caledonia
        \li \inlineimage flags/ne.svg {The flag of Niger} \br \c NE \br Niger
        \li \inlineimage flags/nf.svg {The flag of Norfolk Island} \br \c NF \br Norfolk Island
        \li \inlineimage flags/ng.svg {The flag of Nigeria} \br \c NG * \br Nigeria
    \row
        \li \inlineimage flags/ni.svg {The flag of Nicaragua} \br \c NI \br Nicaragua
        \li \inlineimage flags/nl.svg {The flag of Netherlands} \br \c NL * \br Netherlands
        \li \inlineimage flags/no.svg {The flag of Norway} \br \c NO * \br Norway
        \li \inlineimage flags/np.svg {The flag of Nepal} \br \c NP \br Nepal
        \li \inlineimage flags/nr.svg {The flag of Nauru} \br \c NR \br Nauru
        \li \inlineimage flags/nu.svg {The flag of Niue} \br \c NU \br Niue
    \row
        \li \inlineimage flags/nz.svg {The flag of New Zealand} \br \c NZ * \br New Zealand
        \li \inlineimage flags/om.svg {The flag of Oman} \br \c OM \br Oman
        \li \inlineimage flags/pa.svg {The flag of Panama} \br \c PA \br Panama
        \li \inlineimage flags/pe.svg {The flag of Peru} \br \c PE * \br Peru
        \li \inlineimage flags/pf.svg {The flag of French Polynesia} \br \c PF \br French Polynesia
        \li \inlineimage flags/pg.svg {The flag of Papua New Guinea} \br \c PG \br Papua New Guinea
    \row
        \li \inlineimage flags/ph.svg {The flag of Philippines} \br \c PH \br Philippines
        \li \inlineimage flags/pk.svg {The flag of Pakistan} \br \c PK \br Pakistan
        \li \inlineimage flags/pl.svg {The flag of Poland} \br \c PL * \br Poland
        \li \inlineimage flags/fr.svg {The flag of Saint Pierre and Miquelon} \br \c PM * \br Saint Pierre and Miquelon
        \li \inlineimage flags/pn.svg {The flag of Pitcairn Islands} \br \c PN \br Pitcairn Islands
        \li \inlineimage flags/pr.svg {The flag of Puerto Rico} \br \c PR \br Puerto Rico
    \row
        \li \inlineimage flags/ps.svg {The flag of Palestine} \br \c PS * \br Palestine
        \li \inlineimage flags/pt.svg {The flag of Portugal} \br \c PT \br Portugal
        \li \inlineimage flags/pw.svg {The flag of Palau} \br \c PW \br Palau
        \li \inlineimage flags/py.svg {The flag of Paraguay} \br \c PY \br Paraguay
        \li \inlineimage flags/qa.svg {The flag of Qatar} \br \c QA \br Qatar
        \li \inlineimage flags/fr.svg {The flag of Réunion} \br \c RE * \br Réunion
    \row
        \li \inlineimage flags/ro.svg {The flag of Romania} \br \c RO * \br Romania
        \li \inlineimage flags/rs.svg {The flag of Serbia} \br \c RS \br Serbia
        \li \inlineimage flags/ru.svg {The flag of Russia} \br \c RU * \br Russia
        \li \inlineimage flags/rw.svg {The flag of Rwanda} \br \c RW \br Rwanda
        \li \inlineimage flags/sa.svg {The flag of Saudi Arabia} \br \c SA \br Saudi Arabia
        \li \inlineimage flags/sb.svg {The flag of Solomon Islands} \br \c SB \br Solomon Islands
    \row
        \li \inlineimage flags/sc.svg {The flag of Seychelles} \br \c SC \br Seychelles
        \li \inlineimage flags/sd.svg {The flag of Sudan} \br \c SD \br Sudan
        \li \inlineimage flags/se.svg {The flag of Sweden} \br \c SE * \br Sweden
        \li \inlineimage flags/sg.svg {The flag of Singapore} \br \c SG \br Singapore
        \li \inlineimage flags/sh.svg {The flag of Saint Helena, Ascension and Tristan da Cunha} \br \c SH \br Saint Helena, Ascension and Tristan da Cunha
        \li \inlineimage flags/si.svg {The flag of Slovenia} \br \c SI \br Slovenia
    \row
        \li \inlineimage flags/no.svg {The flag of Svalbard and Jan Mayen} \br \c SJ * \br Svalbard and Jan Mayen
        \li \inlineimage flags/sk.svg {The flag of Slovakia} \br \c SK \br Slovakia
        \li \inlineimage flags/sl.svg {The flag of Sierra Leone} \br \c SL * \br Sierra Leone
        \li \inlineimage flags/sm.svg {The flag of San Marino} \br \c SM \br San Marino
        \li \inlineimage flags/sn.svg {The flag of Senegal} \br \c SN \br Senegal
        \li \inlineimage flags/so.svg {The flag of Somalia} \br \c SO \br Somalia
    \row
        \li \inlineimage flags/sr.svg {The flag of Suriname} \br \c SR \br Suriname
        \li \inlineimage flags/ss.svg {The flag of South Sudan} \br \c SS \br South Sudan
        \li \inlineimage flags/st.svg {The flag of São Tomé and Príncipe} \br \c ST \br São Tomé and Príncipe
        \li \inlineimage flags/sv.svg {The flag of El Salvador} \br \c SV \br El Salvador
        \li \inlineimage flags/sx.svg {The flag of Sint Maarten} \br \c SX \br Sint Maarten
        \li \inlineimage flags/sy.svg {The flag of Syria} \br \c SY \br Syria
    \row
        \li \inlineimage flags/sz.svg {The flag of Eswatini} \br \c SZ \br Eswatini
        \li \inlineimage flags/tc.svg {The flag of Turks and Caicos Islands} \br \c TC \br Turks and Caicos Islands
        \li \inlineimage flags/td.svg {The flag of Chad} \br \c TD * \br Chad
        \li \inlineimage flags/tf.svg {The flag of French Southern Territories} \br \c TF \br French Southern Territories
        \li \inlineimage flags/tg.svg {The flag of Togo} \br \c TG \br Togo
        \li \inlineimage flags/th.svg {The flag of Thailand} \br \c TH * \br Thailand
    \row
        \li \inlineimage flags/tj.svg {The flag of Tajikistan} \br \c TJ \br Tajikistan
        \li \inlineimage flags/tk.svg {The flag of Tokelau} \br \c TK \br Tokelau
        \li \inlineimage flags/tl.svg {The flag of Timor-Leste} \br \c TL \br Timor-Leste
        \li \inlineimage flags/tm.svg {The flag of Turkmenistan} \br \c TM \br Turkmenistan
        \li \inlineimage flags/tn.svg {The flag of Tunisia} \br \c TN * \br Tunisia
        \li \inlineimage flags/to.svg {The flag of Tonga} \br \c TO \br Tonga
    \row
        \li \inlineimage flags/tr.svg {The flag of Türkiye} \br \c TR * \br Türkiye
        \li \inlineimage flags/tt.svg {The flag of Trinidad and Tobago} \br \c TT \br Trinidad and Tobago
        \li \inlineimage flags/tv.svg {The flag of Tuvalu} \br \c TV \br Tuvalu
        \li \inlineimage flags/tw.svg {The flag of Taiwan} \br \c TW \br Taiwan
        \li \inlineimage flags/tz.svg {The flag of Tanzania} \br \c TZ \br Tanzania
        \li \inlineimage flags/ua.svg {The flag of Ukraine} \br \c UA * \br Ukraine
    \row
        \li \inlineimage flags/ug.svg {The flag of Uganda} \br \c UG \br Uganda
        \li \inlineimage flags/us.svg {The flag of United States Minor Outlying Islands} \br \c UM * \br United States Minor Outlying Islands
        \li \inlineimage flags/us.svg {The flag of United States} \br \c US * \br United States
        \li \inlineimage flags/uy.svg {The flag of Uruguay} \br \c UY \br Uruguay
        \li \inlineimage flags/uz.svg {The flag of Uzbekistan} \br \c UZ \br Uzbekistan
        \li \inlineimage flags/va.svg {The flag of Vatican City} \br \c VA \br Vatican City
    \row
        \li \inlineimage flags/vc.svg {The flag of Saint Vincent and the Grenadines} \br \c VC \br Saint Vincent and the Grenadines
        \li \inlineimage flags/ve.svg {The flag of Venezuela} \br \c VE \br Venezuela
        \li \inlineimage flags/vg.svg {The flag of British Virgin Islands} \br \c VG \br British Virgin Islands
        \li \inlineimage flags/vi.svg {The flag of United States Virgin Islands} \br \c VI \br United States Virgin Islands
        \li \inlineimage flags/vn.svg {The flag of Vietnam} \br \c VN \br Vietnam
        \li \inlineimage flags/vu.svg {The flag of Vanuatu} \br \c VU \br Vanuatu
    \row
        \li \inlineimage flags/fr.svg {The flag of Wallis and Futuna} \br \c WF * \br Wallis and Futuna
        \li \inlineimage flags/ws.svg {The flag of Samoa} \br \c WS \br Samoa
        \li \inlineimage flags/ye.svg {The flag of Yemen} \br \c YE * \br Yemen
        \li \inlineimage flags/fr.svg {The flag of Mayotte} \br \c YT * \br Mayotte
        \li \inlineimage flags/za.svg {The flag of South Africa} \br \c ZA \br South Africa
        \li \inlineimage flags/zm.svg {The flag of Zambia} \br \c ZM \br Zambia
    \row
        \li \inlineimage flags/zw.svg {The flag of Zimbabwe} \br \c ZW \br Zimbabwe
        \li \inlineimage flags/gb-eng.svg {The flag of England} \br \c GB-ENG \br England
        \li \inlineimage flags/gb-sct.svg {The flag of Scotland} \br \c GB-SCT \br Scotland
        \li \inlineimage flags/gb-wls.svg {The flag of Wales} \br \c GB-WLS \br Wales
        \li \inlineimage flags/au-aboriginal.svg {The flag of Australian Aboriginal Flag} \br \c AU * \br Australian Aboriginal Flag
    \endtable

    \section1 Territories

    The other territories have flags of their own. These fly the flag of the country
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

    \section1 Subdivisions

    A subdivision with a flag of its own is constructed by its ISO 3166-2 code, and
    QCountryFlag::subdivisions() lists those of a country:

    \code
    for (const QString &code : QCountryFlag::subdivisions(u"GB"))
        qDebug() << code << QCountryFlag(code).name(); // "GB-ENG" "England", ...
    \endcode

    \image flags/gb-eng.svg The flag of England

    England: \c GB-ENG, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gb-sct.svg The flag of Scotland

    Scotland: \c GB-SCT, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    \image flags/gb-wls.svg The flag of Wales

    Wales: \c GB-WLS, 5:3. Drawn from public-domain artwork from Wikimedia Commons.

    Northern Ireland (\c GB-NIR) has had no official flag of its own since 1972 and is not
    included.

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

    \section1 Flags a Program Supplies

    Some flags are not in Nt Flags because their design is under copyright and may be reproduced
    only with permission, such as the Torres Strait Islander Flag, whose copyright the Torres
    Strait Island Regional Council manages. A program that has that permission, and artwork it may
    use, registers the flag with QCountryFlag::registerFlag(); from then on it is drawn and looked
    up like any other:

    \code
    QFile file(QStringLiteral(":/flags/torres-strait.svg")); // with the copyright holder's permission
    if (file.open(QIODevice::ReadOnly))
        QCountryFlag::registerFlag(u"AU", u"torres-strait", file.readAll(),
                                   QStringLiteral("Torres Strait Islander Flag"));

    QCountryFlag flag("AU", u"torres-strait");
    \endcode

    A program can register a flag for a code Nt Flags has no flag for in the same way, including a
    subdivision by its ISO 3166-2 code. It cannot replace a flag of Nt Flags.

    \sa QCountryFlag
*/
