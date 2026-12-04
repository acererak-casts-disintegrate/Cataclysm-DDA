# Compilers Supported

| Compiler                                             | Oldest Version |
| :---                                                 | ---: |
| [GCC](https://gcc.gnu.org)                           | [9.3](https://gcc.gnu.org/onlinedocs/gcc-9.3.0/gcc/) |
| [clang](https://clang.llvm.org)                      | [13.0](https://releases.llvm.org/13.0.0/docs/index.html) |
| [MinGW-w64](https://www.mingw-w64.org)               | [UCRT 14.2.0](https://www.mingw-w64.org/downloads/)  |
| [Visual Studio](https://visualstudio.microsoft.com/) | [2019](COMPILING-VS-VCPKG.md) |
| [XCode](https://developer.apple.com/xcode)           | [11.4](https://developer.apple.com/documentation/xcode-release-notes/xcode-11_4-release-notes) <br/> [macOS 10.15](https://en.wikipedia.org/wiki/MacOS_Catalina) |

Our goal with compiler support is to make it as easy as possible for new
contributors to get started with development of the game, while also using the
newest compilers (and thus language standards) that we can.

To that end, we aim to support GCC and clang up to the newest stable versions
and back to those shipping in any supported version of a popular distribution
or relevant development environment, including Ubuntu, Debian, MSYS, and XCode.

In practice, compiler support is set by what this fork's CI builds:

* Clang 13 on Ubuntu 22.04, the oldest supported Clang, built and tested by
  [`matrix.yml`](../../.github/workflows/matrix.yml).
* Ubuntu 22.04's default GCC, which builds the Linux release package in
  [`release.yml`](../../.github/workflows/release.yml).
* MSVC on Windows Server 2022, built and tested by
  [`msvc-full-features.yml`](../../.github/workflows/msvc-full-features.yml)
  and used for the Windows release packages.
* The XCode on GitHub's macOS 15 runners[^1], which builds the macOS release
  packages for macOS 10.15 or later.
* The system compilers of FreeBSD and OpenBSD (Clang) and NetBSD (GCC), built
  and tested by [`bsd.yml`](../../.github/workflows/bsd.yml).

GCC 9.3, the oldest GCC in the table, is not tested by CI.

[^1]: [GitHub Actions Runner Images](https://github.com/actions/runner-images?tab=readme-ov-file#available-images)

macOS 10.15+ (macOS Catalina) had 96.0% [market
share](https://gs.statcounter.com/os-version-market-share/macos/desktop/worldwide)[^2]
when it became the minimum, and that corresponds to [XCode 11.4](https://xcodereleases.com/).

[^2]: [macOS releases past 10.15 series can not be estimated faithfully](https://bugs.webkit.org/show_bug.cgi?id=216593)

With the supported compilers we can get all the C++17 language
features and [most but not all of the C++17 library
features](https://en.cppreference.com/w/cpp/compiler_support/17).  The
following C++17 features are not supported widely enough for us to use:

* Parallel algorithms and execution policies.
* Hardware interference size.
* File system library (note, we already have a backported version of the
  filesystem library bundled with CDDA, so that can be used instead).
* Polymorphic memory resources.
* Mathematical special functions.
* Elementary string conversions for floating point.
* Array support in `std::shared_ptr` and `weak_ptr`.

Some of these are not even supported in the latest XCode so we cannot expect to
use them for many years.

The limiting factor preventing us from using newer C++ features is primarily
XCode, where we would probably want version 13 before moving to C++20.

## Mingw and Mingw-w64

We use Mingw for cross-compilation of Windows versions on Linux.
It is currently used both in the tests and for the Windows release binaries.

## MSYS2

MSYS2 is [a way to build the project](COMPILING-MSYS.md) on Windows.
At the time of writing it offers gcc 13.3 or [higher](https://packages.msys2.org/search?q=gcc).

MSYS also [provides](https://packages.msys2.org/search?&q=clang) clang.
We don't currently support using clang here, but work to that end is welcome.

## XCode

Since macOS can be harder to update we have active developers and users on
unsupported versions of macOS we would like to support.  To support a reasonable
number of users we aim to support at least 95% of users by macOS market share.

The game targets macOS 10.15 or later (`-mmacosx-version-min=10.15` in the
[`Makefile`](../../Makefile)), so the oldest relevant compiler is XCode 11.4.
Versions older than the one on GitHub's runners are not tested.

To monitor macOS market share we have a helper script in
tools/macos-market-share.py.  Download the CSV-formatted data from
[statcounter](https://gs.statcounter.com/os-version-market-share/macos/desktop/worldwide)
and process it with that script to get a summary of cumulative market share as
it varies across time.  For example, this output:

```
2021-05 :: 10.11:  8.2  10.12: 11.0  10.13: 18.3  10.14: 27.0  10.15: 98.1
2021-06 :: 10.11:  6.6  10.12:  9.3  10.13: 16.3  10.14: 24.6  10.15: 99.0
2021-07 :: 10.11:  4.7  10.12:  7.4  10.13: 14.2  10.14: 22.1  10.15: 99.3
```

shows that cumulative market share for versions up to 10.11 first dropped below
5% in 2021-07, at which point we (following the above guidelines) allowed
ourselves to drop support for 10.11.
