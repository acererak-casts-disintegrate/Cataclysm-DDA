# Contributing

This is an unofficial fork of Cataclysm: Dark Days Ahead, based on 0.I-1 and developed on the `0.I-custom` branch. Its changes are listed in [CHANGES.md](../CHANGES.md). Report problems with it here, never to the official project: see [ISSUES.md](../ISSUES.md).

## Licensing and authorship

Cataclysm: Dark Days Ahead is released under the Creative Commons Attribution ShareAlike 3.0 licence. The code and content of the game are free to use, modify and redistribute for any purpose whatsoever. See https://creativecommons.org/licenses/by-sa/3.0/ for details. Any contribution you make is covered by the same licence, irrevocably.

When you port content from another fork or project, keep its authors' attribution: preserve the original commits' authorship where you can, or credit the source in the commit message and in [CHANGES.md](../CHANGES.md).

This fork is developed with AI assistance (see the FAQ in [README.md](../README.md)). AI-assisted contributions are accepted on the same terms as any other: you are responsible for checking that they are correct and that you have the right to submit them.

## Using a good text editor

Most of the game data is defined in JSON files. They are meant to be easy to edit, but there are some pitfalls. Windows Notepad can get you into trouble, because it likes to insert a special character called a [BOM](https://en.wikipedia.org/wiki/Byte_order_mark) at the start of the file, which the game rejects with an error that points to this page. Use an editor that saves UTF-8 without a BOM, such as [Notepad++](https://notepad-plus-plus.org/) or Visual Studio Code.

## Before you submit a change

* **C++:** follow [CODE_STYLE.md](c++/CODE_STYLE.md); `make astyle-check` must pass.
* **JSON:** format with `tools/format/json_formatter.cgi` and follow [JSON_STYLE.md](JSON/JSON_STYLE.md). This fork keeps the 0.I data format: check that `src/` parses any field you copy from a newer upstream version.
* **Tests:** build and run the unit tests (see [Unit tests](#unit-tests)) and test in game (see [TESTING_YOUR_CHANGES.md](TESTING_YOUR_CHANGES.md)).
* **Player-facing English text:** regenerate the British English translation with `lang/update_en_GB.sh` (see [TRANSLATING.md](TRANSLATING.md#british-english)).
* **User-visible changes:** add an entry to [CHANGES.md](../CHANGES.md).

[DEVELOPER_TOOLING.md](c++/DEVELOPER_TOOLING.md) covers editor integration for `astyle` and `clang-tidy`.

## Example workflow

Fork the repository on GitHub, then clone your fork and add this repository as `upstream`:

```bash
git clone https://github.com/YOUR_USERNAME/Cataclysm-DDA.git
cd Cataclysm-DDA
git remote add upstream https://github.com/acererak-casts-disintegrate/Cataclysm-DDA.git
git fetch upstream
```

Create a branch from `0.I-custom` for each feature or set of related fixes, and keep your own copy of `0.I-custom` clean so that it can always be updated from `upstream`:

```bash
git checkout -b new_feature upstream/0.I-custom
# ... edit, build, test ...
git add <files>
git commit
git push -u origin new_feature
```

Then open a pull request against `0.I-custom` and fill in the template. If it isn't ready for review yet, open it as a [draft](https://docs.github.com/en/pull-requests/collaborating-with-pull-requests/proposing-changes-to-your-work-with-pull-requests/about-pull-requests#draft-pull-requests). To close an issue when the pull request merges, use a [closing keyword](https://docs.github.com/en/issues/tracking-your-work-with-issues/using-issues/linking-a-pull-request-to-an-issue) such as `Fixes #123`.

To bring your branch up to date:

```bash
git fetch upstream
git merge upstream/0.I-custom
```

## Unit tests

The test suite lives in `tests/`. `make tests` (or an ordinary `make`) builds `tests/cata_test`, which runs every test with no arguments; `--help` lists its options. While iterating, run only the tests you need by tag or name, and test mods with `--mods`:

```bash
make -j"$(nproc)" tests RELEASE=1 TILES=0 SOUND=0 LOCALIZE=0
./tests/cata_test "[tag]"
./tests/cata_test --mods=aftershock "[tag]"
```

If you use Visual Studio without `make`, see [Visual Studio-specific advice](c++/COMPILING-VS-VCPKG.md#running-unit-tests). To write a test, see [TESTING.md](c++/TESTING.md).

## In-game testing and the debug menu

The debug menu lets you set up the conditions to test a change without playing to them. It has no default key: press `Escape`, then `1` to open the key bindings, scroll almost to the bottom and press `+`, choose the *Debug menu* entry and press the key you want to use. Start a new world and character, then press that key. [TESTING_YOUR_CHANGES.md](TESTING_YOUR_CHANGES.md) describes what the menu can do.

## Doxygen comments

Documenting classes and class members makes the code easier to read, and new Doxygen comments for existing classes are welcome.

Use this template for classes:

```cpp
/**
 * Brief description
 *
 * Lengthy description with many words. (optional)
 */
class foo {
```

Use this template for functions:

```cpp
/**
 * Brief description
 *
 * Lengthy description with many words. (optional)
 * @param param1 Description of param1 (optional)
 * @return Description of return (optional)
 */
int foo(int param1);
```

Use this template for member variables:

```cpp
/** Brief description **/
int foo;
```

Helpful pages:

* [Doxygen Manual - Special Commands](https://www.doxygen.nl/manual/commands.html)
* [Doxygen Manual - Standard Markdown](https://www.doxygen.nl/manual/markdown.html#markdown_std)
* [Doxygen Manual - Frequently Asked Questions](https://www.doxygen.nl/manual/faq.html)

### Guidelines for adding documentation

* Doxygen comments should describe behaviour towards the outside, not implementation, but since many classes in Cataclysm are intertwined, it's often necessary to describe implementation.
* Describe things that aren't obvious from the name.
* Don't describe redundantly: `/** Map **/; map* map;` is not a helpful comment.
* When documenting X, describe how X interacts with other components, not just what X itself does.

### Building the documentation locally

* Install Doxygen.
* Run `doxygen doxygen_doc/doxygen_conf.txt`.
* Open `doxygen_doc/html/index.html` in a browser.

## More

* [DEVELOPER_FAQ.md](DEVELOPER_FAQ.md): common questions about adding content and code.
* [MODDING.md](MODDING.md) and [JSON/JSON_INFO.md](JSON/JSON_INFO.md): the data formats.
