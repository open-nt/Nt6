<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="pl_PL" sourcelanguage="en_GB">
<context>
    <name>Ctx</name>
    <message>
        <location filename="a.cpp" line="3"/>
        <location filename="b dir/c.cpp" line="4"/>
        <source>Quote " backslash \ tab	 newline
next line and a very long text that will need to be wrapped somewhere around the seventy ninth column, surely, yes indeed it will</source>
        <oldsource>old "src"</oldsource>
        <comment>disamb|with pipe</comment>
        <oldcomment>oldcomm</oldcomment>
        <extracomment>line one
line two</extracomment>
        <translatorcomment>tc one
tc two</translatorcomment>
        <translation>Ünïcødé ✓ text</translation>
    </message>
    <message id="my.id">
        <source>with id</source>
        <translation variants="yes"><lengthvariant>long one</lengthvariant><lengthvariant>short</lengthvariant></translation>
    </message>
    <message numerus="yes">
        <source>%n apples</source>
        <translation type="unfinished"><numerusform>a</numerusform><numerusform>b</numerusform></translation>
        <extra-po-msgid_plural>%n apple(s)</extra-po-msgid_plural>
    </message>
    <message>
        <source>a
</source>
        <translation>b
</translation>
    </message>
    <message>
        <source></source>
        <comment>empty src</comment>
        <translation>x</translation>
    </message>
    <message>
        <source>line1
line2
line3</source>
        <translation>c</translation>
    </message>
</context>
<context>
    <name></name>
    <message>
        <source>no context</source>
        <translation>nc</translation>
    </message>
</context>
<context>
    <name>Ctx|pipe</name>
    <message>
        <source>pipe ctx</source>
        <translation>pc</translation>
    </message>
</context>
</TS>
