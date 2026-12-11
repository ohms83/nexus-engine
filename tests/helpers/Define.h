#pragma once

#ifdef GTEST_USES_POSIX_RE
    //! Cross platform digits matching regex.
    #define NXS_DIGIT_RE "[0-9]+"
#else
    //! Cross platform digits matching regex.
    #define NXS_DIGIT_RE "\\d+"
#endif