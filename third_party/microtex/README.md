# MicroTeX (vendored, modified)

Lays out LaTeX math in process, so zwriter needs no TeX installation. Used only through `src/Equation.cpp`.

- Source: https://github.com/NanoMichael/MicroTeX, commit `0e3707f6dafebb121d98b53c64364d16fefe481d`
- License: MIT (`LICENSE`). It is a port of JLaTeXMath, used here under its MIT option
  (`licenses/JLaTeXMath-MIT.txt`).
- `src/` is upstream's `src/`, `fonts/` its `res/fonts/`. The fonts are embedded in zwriter by
  `src/microtex.qrc`.

## Left out

| What | Why |
|---|---|
| `res/greek`, `res/cyrillic` | GPL; zwriter is MIT. Greek uses the math fonts, also in `\text{}` |
| `fonts/maths/special.ttf` | Origin and license of its glyphs unknown (upstream issue 85) |
| `fonts/latin/{r,bx,i,tt,ss,bi,sb,sbi,si}10.ttf` | Undocumented upstream; their outlines match cm-super, which is GPL. They only held `« » ‹ › ‰ ‱`, now drawn with a text font |
| `res/**/*.xml` and `src/res/parser` | Only needed for those alphabets; also removes the tinyxml2 dependency |
| Cairo, Skia and GDI+ backends, samples, Meson and qmake files | Not used |

## Changed

The spike on which this is based (`spikes/microtex` on the `spike/microtex` branch) lists what upstream
gets wrong. In short:

- **Crashes and hangs on incomplete or hostile input.** Empty arguments, tables with uneven rows or
  spans, `smallmatrix`, very tall delimiters, out-of-range numbers, reads past the end of the source.
  Nesting, macro expansion, table size and total work are bounded (`DepthGuard`, `core/limits.h`).
- **Nothing carries over from one formula to the next.** Predefined formulas and symbols are copied
  before use, and commands that change global state are gone.
- **Removed commands**: `\newcommand`, `\renewcommand`, `\newenvironment`, `\renewenvironment`,
  `\DeclareMathOperator`, `\DeclareMathSizes`, `\definecolor`, `\newcolumntype`, `\arrayrulecolor`,
  `\cornersize`, `\magnification`, `\breakEverywhere`, `\includegraphics`, `\externalFont`, `\fcscore`,
  `\dynamic`, `\XML`, `\multicolumn`, `\multirow`, `\hdotsfor`, `\cellcolor`, `\rowcolor`,
  `\columncolor`, `\longdiv`. They change global state, read files, or index outside the table.
- **Mistakes are reported** in strict mode: missing arguments, `&` and `\\` outside a table.
- **Fonts** load with `QRawFont` from resources and are drawn as outlines. They are not added to the
  application's fonts, and do not depend on the screen's dpi. A font that fails to load is an error.
- `µ` and `\textmu` draw a mu (upstream: a euro sign); `\euro` uses a text font.
- `\lim`, `\max` and the like take their limits above and below in display style.

## Known gaps

- `\cfrac` is set tighter than in LaTeX.

## Fonts

As stated in JLaTeXMath's `LICENSE` and in the fonts themselves:

| Fonts | License |
|---|---|
| `cm*10.ttf` (Computer Modern; AMS and BaKoMa conversions) | `Knuth_License.txt`; `BaKoMa.txt` for the BaKoMa ones |
| `msam10`, `msbm10`, `eufm10`, `eufb10` | `OFL.txt`; `BaKoMa.txt` for `eufm10` and `eufb10` |
| `dsrom10` | `License_for_dsrom.txt` |
| `rsfs10`, `stmary10` | Public domain |
