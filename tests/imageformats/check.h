// MIT License - see LICENSE
//
// The check macro and the test functions of the image format tests, shared by the files of nt_imageformats_tests.
#pragma once

#include <cstdio>

inline int g_imageFormatFailures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_imageFormatFailures;                                                                                   \
        }                                                                                                              \
    } while (0)

// The tests of each group of codecs, called by tests/test_imageformats.cpp.
void testGif();
void testIco();
void testPnm();
void testXbm();
void testXpm();
void testWbmp();
void testTga();
void testTiff();
void testIcns();
