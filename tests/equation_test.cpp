// Equations (src/Equation.cpp, third_party/microtex).
//   V  real equations are valid and paint inside their image
//   E  mistakes give an error, and a preview where possible
//   P  every prefix of every equation (live typing) is survived
//   H  hostile input: nesting, huge sizes, macros, long source
//   S  nothing carries over from one equation to the next
//   F  the bundled fonts all load and stay out of the font database
//   G  size, baseline, resolution, color, painter transform
// Run: QT_QPA_PLATFORM=offscreen ./equation_test
//      ZW_SHOT_DIR=<dir> also saves the V images.
#include "Equation.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QPainter>
#include <QStringList>

#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;
QStringList g_warnings;

void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", qPrintable(what), detail.isEmpty() ? "" : "  -- ", qPrintable(detail));
    if (!ok) {
        ++g_failures;
    }
}

void onMessage(QtMsgType, const QMessageLogContext &, const QString &msg)
{
    g_warnings << msg;
    std::fprintf(stderr, "%s\n", qPrintable(msg));
}

struct Sample {
    const char *name;
    const char *latex;
};

const Sample kSamples[] = {
    {"diode", R"(i_D = I_0\left(e^{\frac{v_D}{\eta V_T}} - 1\right))"},
    {"quadratic", R"(x = \frac{-b \pm \sqrt{b^2 - 4ac}}{2a})"},
    {"ohm", R"(V = IR)"},
    {"gauss", R"(\nabla \cdot \mathbf{E} = \frac{\rho}{\varepsilon_0})"},
    {"ampere", R"(\oint_C \mathbf{B} \cdot d\boldsymbol{\ell} = \mu_0 I + \mu_0\varepsilon_0 \frac{d\Phi_E}{dt})"},
    {"fourier", R"(X(\omega) = \int_{-\infty}^{\infty} x(t)\, e^{-j\omega t}\, dt)"},
    {"dft", R"(X_k = \sum_{n=0}^{N-1} x_n e^{-j 2\pi k n / N})"},
    {"matrix", R"(\begin{bmatrix} V_1 \\ V_2 \end{bmatrix} = \begin{bmatrix} z_{11} & z_{12} \\ z_{21} & z_{22} \end{bmatrix} \begin{bmatrix} I_1 \\ I_2 \end{bmatrix})"},
    {"cases", R"(u(t) = \begin{cases} 0 & t < 0 \\ 1 & t \ge 0 \end{cases})"},
    {"aligned", R"(\begin{aligned} a &= b + c \\ &= d + e + f \end{aligned})"},
    {"impedance", R"(Z = R + j\left(\omega L - \frac{1}{\omega C}\right) = |Z| \angle \theta)"},
    {"transfer", R"(H(s) = \frac{\omega_n^2}{s^2 + 2\zeta\omega_n s + \omega_n^2})"},
    {"contfrac", R"(\cfrac{1}{1 + \cfrac{1}{1 + \cfrac{1}{x}}})"},
    {"roots", R"(\sqrt[3]{x + \sqrt{y + \sqrt{z}}})"},
    {"limit", R"(\lim_{x \to 0} \frac{\sin x}{x} = 1)"},
    {"binomial", R"((x+y)^n = \sum_{k=0}^{n} \binom{n}{k} x^{n-k} y^k)"},
    {"accents", R"(\hat{x} + \bar{y} + \vec{F} + \dot{q} + \ddot{q} + \tilde{n} + \overline{AB} + \widehat{abc})"},
    {"braces", R"(\underbrace{a + \cdots + a}_{n\text{ times}} + \overbrace{b + c}^{2})"},
    {"sets", R"(\forall x \in \mathbb{R},\ \exists n \in \mathbb{N} : n > x \implies \mathcal{L}\{f\} \neq \emptyset)"},
    {"text", R"(P_{\text{out}} = \eta\, P_{\text{in}} \quad \text{for } T < 85\,^\circ\mathrm{C})"},
    {"greek", R"(\alpha\beta\gamma\delta\epsilon\zeta\eta\theta\lambda\mu\xi\pi\rho\sigma\tau\phi\chi\psi\omega\ \Gamma\Delta\Theta\Lambda\Xi\Pi\Sigma\Phi\Psi\Omega)"},
    {"operators", R"(\max_{x} f(x) + \sin^2 x + \int_0^1 x\,dx + \inf_{n} a_n)"},
    {"units", "C = 10\\,\u00b5\\mathrm{F},\\ R = 5\\,\\text{k\u03a9 \u00b15 \u20ac}"},
    {"quotes", "\\text{\u00abA\u00bb \u2039B\u203a 5 \u2030} + \u00abx\u00bb + \\textperthousand"},
    {"slots", "\\frac{\u25a1}{\u25a1} + \\sqrt{\u25a1}"},
    {"empties", R"(\frac{}{} + \sqrt{} + x^{} + \mathbf{} + \hat{} + \text{})"},
};

QImage image(const QString &latex)
{
    return Equation::parse(latex, 12).toImage(300, Qt::black, Qt::white);
}

bool hasInk(const QImage &img)
{
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (qGray(img.pixel(x, y)) < 128) {
                return true;
            }
        }
    }
    return false;
}

bool inkOnEdge(const QImage &img)
{
    for (int x = 0; x < img.width(); ++x) {
        if (qGray(img.pixel(x, 0)) < 250 || qGray(img.pixel(x, img.height() - 1)) < 250) {
            return true;
        }
    }
    for (int y = 0; y < img.height(); ++y) {
        if (qGray(img.pixel(0, y)) < 250 || qGray(img.pixel(img.width() - 1, y)) < 250) {
            return true;
        }
    }
    return false;
}

QStringList mistakes()
{
    return {QStringLiteral("\\frac{a}{"), QStringLiteral("{"), QStringLiteral("}"), QStringLiteral("a + {b"), QStringLiteral("\\nosuch{x}"),
            QStringLiteral("\\left( x"), QStringLiteral("\\begin{matrix} a & b"), QStringLiteral("\\sqrt["), QStringLiteral("a & b"),
            QStringLiteral("\\frac"), QStringLiteral("\\frac{a}"), QStringLiteral("\\begin{matrix}{a & b}\\end{matrix}"), QStringLiteral("\\multicolumn{2}{c}{x}"), QStringLiteral("\\begin{nosuch}x\\end{nosuch}")};
}

QStringList hostile()
{
    return {QStringLiteral("{").repeated(9000),
            QStringLiteral("\\sqrt{").repeated(1200) + QLatin1Char('x') + QStringLiteral("}").repeated(1200),
            QStringLiteral("x^{").repeated(2000) + QStringLiteral("}").repeated(2000),
            QStringLiteral("\\left(").repeated(1500), QStringLiteral("\\begin{matrix}").repeated(600),
            QStringLiteral("\\rule{99999999cm}{99999999cm}"), QStringLiteral("\\kern{-99999cm}x"), QStringLiteral("\\scalebox{1e30}{x}"),
            QStringLiteral("\\newcommand{\\zz}{\\zz\\zz}\\zz"), QStringLiteral("\\renewcommand{\\frac}[2]{x}"),
            QStringLiteral("\\DeclareMathOperator{\\qq}{qq}\\qq"), QStringLiteral("x").repeated(20000),
            QString(QChar(0xd83d)), QStringLiteral("\U0001F600"), QStringLiteral("日本 \\text{日本 Привет αβγ}"), QString(QChar(0)),
            QStringLiteral("\\char0 \\char99999999"), QStringLiteral("$$$"), QStringLiteral("\\text{a $"), QStringLiteral("\\"),
            QStringLiteral("x^2^3_4_5"), QStringLiteral("\\end{matrix}"), QStringLiteral("\\multicolumn{99}{c}{x}"),
            QStringLiteral("\\begin{array}{*{99}{*{99}{*{99}{c}}}}x\\end{array}"), QStringLiteral("\\begin{matrix}") + QStringLiteral("&").repeated(3000) + QStringLiteral("\\\\").repeated(3000) + QStringLiteral("\\end{matrix}"),
            QStringLiteral("\\begin{matrix}\\multicolumn{99999999}{c}{x}\\end{matrix}"), QStringLiteral("\\begin{matrix}{a & b \\\\ c \\hline}\\end{matrix}"),
            QStringLiteral("\\begin{matrix}\\hdotsfor{99999999}\\end{matrix}"), QStringLiteral("\\left(").repeated(60) + QLatin1Char('x') + QStringLiteral("\\middle|\\right)").repeated(60),
            QStringLiteral("\\left<\\rule{1cm}{90cm}\\right>"), QStringLiteral("\\left(\\rule{1cm}{9000cm}\\right)"), QStringLiteral("\\overrightarrow{\\rule{9000cm}{1cm}}"),
            QStringLiteral("\\left[\\begin{smallmatrix}a & b\\\\ c\\end{smallmatrix}\\right] \\limits \\nolimits"), QStringLiteral("\\hline"), QStringLiteral("\\middle|"), QStringLiteral("\\right)"),
            QStringLiteral("\\rotatebox{45}{x} \\resizebox{0cm}{0cm}{x} \\genfrac{}{}{}{9}{a}{b}")};
}

} // namespace

int main(int argc, char **argv)
{
    qInstallMessageHandler(onMessage);
    QGuiApplication app(argc, argv);
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");

    // S (first half): what these look like in a fresh process.
    const QStringList probes{QStringLiteral("a+b=c"), QStringLiteral("\\lim_{x} \\sum_{n} \\int_0^1 f"), QStringLiteral("\\fbox{a} \\frac{1}{2} \\rightarrow \\alpha"),
                             QStringLiteral("\\begin{array}{|c|}\\hline a\\\\ \\hline\\end{array} \\textcolor{red}{x} \\ovalbox{y}")};
    QList<QImage> fresh;
    for (const QString &p : probes) {
        fresh << image(p);
        check(Equation::parse(p, 12).isValid(), QStringLiteral("S probe is valid"), p + QStringLiteral(" ") + Equation::parse(p, 12).error());
    }

    // V
    for (const Sample &s : kSamples) {
        const Equation eq = Equation::parse(QString::fromUtf8(s.latex), 12);
        const QImage img = eq.toImage(600, Qt::black, Qt::white);
        check(eq.isValid() && hasInk(img) && !inkOnEdge(img), QStringLiteral("V %1").arg(QLatin1String(s.name)),
              eq.error() + (inkOnEdge(img) ? QStringLiteral(" ink on the edge") : QString()));
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            img.save(QDir(shots).filePath(QStringLiteral("equation-%1.png").arg(QLatin1String(s.name))));
        }
    }

    // E
    for (const QString &s : mistakes()) {
        const Equation eq = Equation::parse(s, 12);
        check(!eq.isValid() && !eq.error().isEmpty() && !eq.error().contains(QLatin1Char('\n')), QStringLiteral("E error for %1").arg(s),
              eq.error() + (eq.isNull() ? QStringLiteral(" [no preview]") : QString()));
    }
    check(!Equation::parse(QStringLiteral("a + \\nosuch"), 12).isNull(), QStringLiteral("E an unknown command still previews"));
    check(Equation::parse(QString(), 12).isNull() && Equation::parse(QStringLiteral("  "), 12).error().isEmpty(),
          QStringLiteral("E empty source: nothing to paint, no error"));

    // P
    int prefixes = 0;
    int blank = 0;
    for (const Sample &s : kSamples) {
        const QString latex = QString::fromUtf8(s.latex);
        for (int n = 1; n <= latex.size(); ++n) {
            const Equation eq = Equation::parse(latex.left(n), 12);
            blank += eq.toImage(96).isNull() ? 1 : 0;
            ++prefixes;
        }
    }
    check(true, QStringLiteral("P %1 prefixes survived").arg(prefixes), QStringLiteral("%1 with nothing to show").arg(blank));

    // H
    for (const QString &s : hostile()) {
        std::printf("      H %s\n", qPrintable(s.left(40)));
        std::fflush(stdout);
        QElapsedTimer timer;
        timer.start();
        const Equation eq = Equation::parse(s, 12);
        const QImage img = eq.toImage(600);
        check(timer.elapsed() < 10000, QStringLiteral("H in reasonable time"), QStringLiteral("%1 ms").arg(timer.elapsed()));
        check(img.width() <= Equation::kMaxImageSide && img.height() <= Equation::kMaxImageSide && eq.size().width() <= Equation::kMaxSide + 10,
              QStringLiteral("H survived"), eq.error());
    }
    check(!Equation::parse(QStringLiteral("\\rule{99999cm}{1cm}"), 12).error().isEmpty(), QStringLiteral("H a huge rule is an error"));
    check(!Equation::parse(QStringLiteral("\\newcommand{\\zz}{x}\\zz"), 12).isValid(), QStringLiteral("H \\newcommand is refused"));

    // S (second half)
    const QStringList leaks{QStringLiteral("a{+}b{=}c"), QStringLiteral("{\\lim}{\\sum}{\\int}"), QStringLiteral("\\sum\\nolimits_n \\lim\\nolimits_x \\int\\limits_0"),
                            QStringLiteral("\\magnification{3000} x"), QStringLiteral("\\definecolor{red}{rgb}{0,0,1} x"), QStringLiteral("\\cornersize{0.1} x"),
                            QStringLiteral("\\arrayrulecolor{blue} x"), QStringLiteral("\\newcolumntype{c}{r} x"), QStringLiteral("\\DeclareMathSizes{1}{2}{3}{4} x"),
                            QStringLiteral("\\breakEverywhere{true} x"), QStringLiteral("\\makeatletter x"), QStringLiteral("\\Huge x"),
                            QStringLiteral("{\\rightarrow}{\\alpha}"), QStringLiteral("\\textcolor{red}{x"), QStringLiteral("\\text{=+} \\mathbf{+=}")};
    for (const QString &l : leaks) {
        Equation::parse(l, 12).toImage(96);
        for (qsizetype i = 0; i < probes.size(); ++i) {
            if (image(probes.at(i)) != fresh.at(i)) {
                check(false, QStringLiteral("S %1 changed a later equation").arg(l), probes.at(i));
            }
        }
    }
    check(true, QStringLiteral("S %1 sources tried against %2 equations").arg(leaks.size()).arg(probes.size()));

    // F
    const Equation fonts = Equation::parse(QStringLiteral("\\mathbb{R}\\mathfrak{g}\\mathbf{\\mathfrak{g}}\\mathscr{L}\\mathcal{C}\\mathtt{t}\\mathsf{s}\\mathds{1}"
                                                          "\\mathbf{b}\\mathit{i}\\mathbf{\\mathit{b}}\\mathbf{\\mathsf{s}}\\mathit{\\mathsf{s}}\\boldsymbol{\\alpha}"
                                                          "\\boldsymbol{\\nabla}\\llbracket x\\rrbracket\\lesssim\\text{é ü ñ}\\mathbf{\\text{é}}\\mathit{\\text{é}}"),
                                           12);
    check(fonts.isValid() && hasInk(fonts.toImage(300, Qt::black, Qt::white)), QStringLiteral("F every font style"), fonts.error());
    check(g_warnings.filter(QStringLiteral("cannot load font")).isEmpty(), QStringLiteral("F every font loads"), g_warnings.join(QStringLiteral("; ")));
    QStringList leaked;
    for (const char *family : {"cmex10", "cmsy10", "msam10", "special", "jlm_cmbx10"}) {
        if (QFontDatabase::applicationFontFamilies(0).contains(QLatin1String(family))) {
            leaked << QLatin1String(family);
        }
    }
    check(leaked.isEmpty() && QFontDatabase::applicationFontFamilies(0).isEmpty(), QStringLiteral("F no font is registered with the application"));
    check(image(QStringLiteral("\u00b5")) == image(QStringLiteral("\\mu")) && image(QStringLiteral("\\textmu")) == image(QStringLiteral("\\mu"))
              && image(QStringLiteral("\u03bc")) == image(QStringLiteral("\\mu")),
          QStringLiteral("F the micro sign is a mu"));

    QString greek;
    for (char16_t c = 0x391; c <= 0x3c9; ++c) {
        if (c != 0x3a2 && (c <= 0x3a9 || c >= 0x3b1)) {
            const QString letter(QChar{c});
            const Equation math = Equation::parse(letter, 12);
            const Equation text = Equation::parse(QStringLiteral("\\text{%1}").arg(letter), 12);
            if (!math.isValid() || !text.isValid()) {
                greek += letter;
            }
        }
    }
    check(greek.isEmpty(), QStringLiteral("F typed Greek letters, in math and in text"), greek);
    check(Equation::parse(QStringLiteral("50\\% \\{a\\}"), 12).isValid(), QStringLiteral("F escaped braces and percent"));

    // G
    const Equation x = Equation::parse(QStringLiteral("x"), 12);
    const Equation big = Equation::parse(QStringLiteral("x"), 24);
    const Equation frac = Equation::parse(QStringLiteral("\\frac{a}{b}"), 12);
    const Equation small = Equation::parse(QStringLiteral("\\frac{a}{b}"), 12, Equation::Style::Inline);
    check(std::abs(big.size().width() - 2 * x.size().width()) < 0.01, QStringLiteral("G size follows the point size"));
    check(x.descent() < 2.0 && frac.descent() > 6.0 && frac.descent() < frac.size().height(), QStringLiteral("G descent below the baseline"),
          QStringLiteral("x %1, fraction %2 of %3").arg(x.descent()).arg(frac.descent()).arg(frac.size().height()));
    check(small.size().height() < frac.size().height(), QStringLiteral("G inline style is more compact"));
    // Inline the sides are narrow: no letter, and no sample, may touch them.
    QStringList touching;
    QStringList sources;
    for (const Sample &s : kSamples) {
        sources << QString::fromUtf8(s.latex);
    }
    for (char c = 'A'; c <= 'z'; ++c) {
        if (QChar::fromLatin1(c).isLetter()) {
            sources << QString(QLatin1Char(c)) << QStringLiteral("\\mathcal{%1}").arg(QLatin1Char(c)) << QStringLiteral("\\hat{%1}").arg(QLatin1Char(c));
        }
    }
    for (const QString &source : std::as_const(sources)) {
        const QImage img = Equation::parse(source, 12, Equation::Style::Inline).toImage(300, Qt::black, Qt::white);
        for (int y = 0; y < img.height(); ++y) {
            if (qGray(img.pixel(0, y)) < 128 || qGray(img.pixel(img.width() - 1, y)) < 128) {
                touching << source;
                break;
            }
        }
    }
    check(touching.isEmpty(), QStringLiteral("G inline, nothing is cut off at the sides"), touching.join(QLatin1Char('|')));
    const QImage at600 = frac.toImage(600);
    check(std::abs(at600.width() / 600.0 * 72.0 - frac.size().width()) < 0.2 && std::abs(at600.dotsPerMeterX() * 0.0254 - 600) < 1,
          QStringLiteral("G the image has its physical size"));
    check(qAlpha(at600.pixel(0, 0)) == 0, QStringLiteral("G transparent background by default"));
    const Equation wide = Equation::parse(QStringLiteral("a+").repeated(100) + QLatin1Char('a'), 12);
    check(wide.toImage(600).width() == Equation::kMaxImageSide && wide.toImage(600).dotsPerMeterX() * 0.0254 < 600, QStringLiteral("G a wide image is capped"));

    QImage red = frac.toImage(300, Qt::red, Qt::white);
    bool onlyRed = false;
    for (int y = 0; y < red.height(); ++y) {
        for (int c = 0; c < red.width(); ++c) {
            const QRgb p = red.pixel(c, y);
            onlyRed = onlyRed || p == qRgb(255, 0, 0);
            if (qRed(p) != 255) {
                onlyRed = false;
                y = red.height();
                break;
            }
        }
    }
    check(onlyRed, QStringLiteral("G color"));

    // The caller's transform is respected and restored, on any device dpi.
    const auto painted = [&](int dotsPerMeter) {
        QImage img(200, 200, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::white);
        img.setDotsPerMeterX(dotsPerMeter);
        img.setDotsPerMeterY(dotsPerMeter);
        QPainter p(&img);
        p.translate(100, 100);
        p.scale(3, 3);
        const QTransform before = p.transform();
        frac.paint(&p, QPointF(2, 2));
        check(p.transform() == before, QStringLiteral("G the painter's transform is restored"));
        p.end();
        img.setDotsPerMeterX(3780);
        img.setDotsPerMeterY(3780);
        return img;
    };
    const QImage screen = painted(3780);
    check(!hasInk(screen.copy(0, 0, 100, 200)) && hasInk(screen.copy(100, 100, 100, 100)), QStringLiteral("G painted where the transform says"));
    check(screen == painted(47244), QStringLiteral("G the same on a 1200 dpi device"));

    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
