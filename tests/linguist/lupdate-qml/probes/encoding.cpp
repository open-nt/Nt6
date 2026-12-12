// MIT License - see LICENSE
// Qt 4's encoding argument of QCoreApplication::translate().
void texts(int n) {
    QCoreApplication::translate("Enc", "utf8 member", "c", QCoreApplication::UnicodeUTF8);
    QCoreApplication::translate("Enc", "utf8 qapp", "c", QApplication::UnicodeUTF8);
    QCoreApplication::translate("Enc", "utf8 bare", "c", UnicodeUTF8);
    QCoreApplication::translate("Enc", "utf8 spaced", "c", QCoreApplication :: UnicodeUTF8);
    QCoreApplication::translate("Enc", "utf8 sum", "c", UnicodeUTF8 + 0);
    QCoreApplication::translate("Enc", "utf8 other class", "c", X::UnicodeUTF8);
    QCoreApplication::translate("Enc", "utf8 parenthesised", "c", (UnicodeUTF8));
    QCoreApplication::translate("Enc", "utf8 global", "c", ::UnicodeUTF8);
    QCoreApplication::translate("Enc", "utf8 and count", "c", QCoreApplication::UnicodeUTF8, 3);
    QCoreApplication::translate("Enc", "count", "c", n);
    QCoreApplication::translate("Enc", "latin1", "c", QCoreApplication::Latin1);
    QCoreApplication::translate("Enc", "default codec", "c",
                                QCoreApplication::
                                    DefaultCodec);
    QCoreApplication::translate("Enc", "codec for tr", "c", CodecForTr, n);
    QCoreApplication::translate("Enc", "", "c", Latin1);
    const char *noop[] = {QT_TRANSLATE_NOOP3("Enc", "noop3", "c", UnicodeUTF8),
                          QT_TRANSLATE_N_NOOP3("Enc", "n noop3", "c", UnicodeUTF8),
                          QT_TRANSLATE_NOOP3("Enc", "noop3 latin1", "c", Latin1)};
}
