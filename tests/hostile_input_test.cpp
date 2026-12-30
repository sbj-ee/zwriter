// Documents made to break the program (1.35.4).
//   Z zip bombs, deep nesting, endless spaces: refused with a reason
//   P preview pictures: ordinary files only
//   F thousands of damaged ODT and RTF files: any result, but no crash or hang
//     (CI runs this under ASan and UBSan; the seed is fixed)

#include "DocumentIo.hpp"
#include "OdfXml.hpp"
#include "PreviewPane.hpp"
#include "ZipPackage.hpp"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>

#include <sys/stat.h>

#include <cstdio>

namespace {
int g_failures = 0;
QString g_dir;

void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail.isEmpty() ? "" : "  -- ", qPrintable(detail));
    g_failures += ok ? 0 : 1;
}

QByteArray content(const QByteArray &body)
{
    return "<?xml version=\"1.0\"?><office:document-content"
           " xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
           " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
           " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\""
           " xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
           " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\"><office:automatic-styles>"
           "<style:style style:name=\"P1\" style:family=\"paragraph\"><style:paragraph-properties fo:margin-left=\"1cm\"/>"
           "<style:text-properties fo:font-size=\"14pt\"/></style:style></office:automatic-styles>"
           "<office:body><office:text>"
        + body + "</office:text></office:body></office:document-content>";
}

bool load(const QString &name, const QByteArray &bytes, QString *error = nullptr, QString *text = nullptr)
{
    const QString path = g_dir + QLatin1Char('/') + name;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) {
        qFatal("cannot write %s", qPrintable(path));
    }
    f.close();
    QTextDocument doc;
    const bool ok = DocumentIo::load(&doc, path, error);
    if (text) {
        *text = doc.toPlainText();
    }
    return ok;
}

QByteArray odt(const QByteArray &body, const QByteArray &extra = QByteArray())
{
    ZipPackage::Package p;
    p.setMember(QStringLiteral("mimetype"), "application/vnd.oasis.opendocument.text");
    p.setMember(QStringLiteral("content.xml"), content(body));
    if (!extra.isEmpty()) {
        p.setMember(QStringLiteral("extra.bin"), extra);
    }
    return p.toData();
}

QByteArray nested(const QByteArray &open, const QByteArray &close, int depth)
{
    return open.repeated(depth) + "<text:p>x</text:p>" + close.repeated(depth);
}

void testLimits()
{
    QString error;
    const QByteArray bomb = odt("<text:p>x</text:p>", QByteArray(200 << 20, '\0'));
    check(!load(QStringLiteral("bomb.odt"), bomb, &error) && error.contains(QLatin1String("far more data")),
          "Z a zip bomb is refused", QStringLiteral("%1 bytes: %2").arg(bomb.size()).arg(error));
    ZipPackage::Package own;
    check(own.readData(bomb, nullptr, ZipPackage::Limit::Trusted), "Z zwriter's own package is never refused");

    const QByteArray list = "<text:list><text:list-item>", listEnd = "</text:list-item></text:list>";
    const auto refusedAsDeep = [&error](const QByteArray &body) {
        error.clear();
        return !load(QStringLiteral("deep.odt"), odt(body), &error) && error.contains(QLatin1String("nested too deeply"));
    };
    check(refusedAsDeep(nested(list, listEnd, 20000)), "Z deep lists are refused", error);
    check(refusedAsDeep(nested("<text:section>", "</text:section>", 100000)), "Z deep sections are refused", error);
    check(refusedAsDeep("<text:p>" + QByteArray("<text:span>").repeated(20000) + "x"
                        + QByteArray("</text:span>").repeated(20000) + "</text:p>"),
          "Z deep spans are refused", error);
    QString text;
    check(load(QStringLiteral("ok.odt"), odt(nested(list, listEnd, 40)), &error, &text) && text.contains(QLatin1Char('x')),
          "Z ordinary nesting opens");
    // The deepest that opens can also be saved.
    {
        const QString path = g_dir + QStringLiteral("/limit.odt");
        check(load(QStringLiteral("limit.odt"), odt(nested(list, listEnd, 250)), &error), "Z nesting near the limit opens", error);
        QTextDocument doc;
        check(DocumentIo::load(&doc, path, &error) && DocumentIo::save(&doc, path, DocumentIo::Format::Odt, &error)
                  && DocumentIo::load(&doc, path, &error),
              "Z and is saved and opened again", error);
    }
    error.clear();
    check(!load(QStringLiteral("spaces.odt"),
                odt("<text:p>" + QByteArray("<text:s text:c=\"10000\"/>").repeated(2000) + "</text:p>"), &error)
              && error.contains(QLatin1String("spaces")),
          "Z endless spaces are refused", error);
    OdfXml::Node root;
    check(!OdfXml::parse(QByteArray("<a>").repeated(5000) + QByteArray("</a>").repeated(5000), &root, &error),
          "Z the XML tree has a depth limit", error);
}

void testPreview()
{
    const QString png = g_dir + QStringLiteral("/a b.png");
    QImage img(8, 8, QImage::Format_RGB32);
    img.fill(Qt::red);
    check(img.save(png), "P setup");
    check(::mkfifo(QFile::encodeName(g_dir + QStringLiteral("/pipe.png")).constData(), 0600) == 0, "P setup: a named pipe");
    PreviewPane pane;
    pane.setBaseDirectory(g_dir);
    const auto get = [&pane](const QString &link) {
        return pane.browser()->loadResource(QTextDocument::ImageResource, QUrl(link));
    };
    check(get(QStringLiteral("a%20b.png")).isValid(), "P a picture next to the document");
    check(get(QUrl::fromLocalFile(png).toString()).isValid(), "P a file: link");
    check(!get(QStringLiteral("/dev/zero")).isValid(), "P not a device");
    check(!get(QStringLiteral("pipe.png")).isValid(), "P not a named pipe");
    check(!get(QStringLiteral("https://example.com/a.png")).isValid(), "P not the web");
}

QByteArray damage(QByteArray b, QRandomGenerator *rng)
{
    static const QList<QByteArray> bits = {"<", ">", "\"", "{", "}", "\\", "\\u-1 ", "\\bin9 ", "-1", "2147483647",
                                           "99999999999", "</text:p>", "<text:list>", "\\pard", "\\cell\\row ",
                                           QByteArray(1, '\0')};
    for (int n = rng->bounded(1, 9); n > 0 && !b.isEmpty(); --n) {
        const int at = rng->bounded(int(b.size()));
        const int length = rng->bounded(1, 40);
        switch (rng->bounded(4)) {
        case 0:
            b[at] = char(rng->bounded(256));
            break;
        case 1:
            b.remove(at, length);
            break;
        case 2:
            b.insert(at, bits.at(rng->bounded(int(bits.size()))));
            break;
        default:
            b.insert(rng->bounded(int(b.size())), b.mid(at, length));
        }
    }
    return b;
}

void testDamaged()
{
    const QByteArray body =
        "<text:h text:outline-level=\"1\">T</text:h><text:p text:style-name=\"P1\">a<text:s text:c=\"3\"/>"
        "<text:span text:style-name=\"P1\">b</text:span><text:tab/><office:annotation office:name=\"c\">"
        "<text:p>note</text:p></office:annotation>x<office:annotation-end office:name=\"c\"/></text:p>"
        "<text:list><text:list-item><text:p>i</text:p></text:list-item></text:list><table:table>"
        "<table:table-column table:number-columns-repeated=\"2\"/><table:table-row>"
        "<table:table-cell table:number-columns-spanned=\"2\"><text:p>c</text:p></table:table-cell>"
        "</table:table-row></table:table>";
    const QByteArray rtf = "{\\rtf1\\ansi{\\fonttbl{\\f0 Arial;}}\\pard\\qc\\li720\\fs28\\b Bold\\b0\\par "
                           "\\u8364?{\\super 2}{\\*\\zwscript ^_ 24}\\trowd\\cellx100\\intbl a\\cell b\\cell\\row\\pard "
                           "{\\pict\\pngblip\\picwgoal100\\pichgoal100 89504e470d0a1a0a}\\par}";
    QRandomGenerator rng(20261230);
    QElapsedTimer clock;
    clock.start();
    qint64 slowest = 0;
    int n = 0;
    for (; n < 3000 && clock.elapsed() < 40000; ++n) {
        const qint64 before = clock.elapsed();
        switch (n % 3) {
        case 0:
            load(QStringLiteral("f.odt"), odt(damage(body, &rng)));
            break;
        case 1:
            load(QStringLiteral("f.odt"), damage(odt(body), &rng));
            break;
        default:
            load(QStringLiteral("f.rtf"), damage(rtf, &rng));
        }
        slowest = qMax(slowest, clock.elapsed() - before);
    }
    check(slowest < 10000, "F damaged files: no crash, none slow", QStringLiteral("%1 files, slowest %2 ms").arg(n).arg(slowest));
}
} // namespace

int main(int argc, char **argv)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    g_dir = tmp.path();
    testLimits();
    testPreview();
    testDamaged();
    std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
