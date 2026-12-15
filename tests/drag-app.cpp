// Testprogramm für tests/drag-screens.sh: je Bildschirm ein Fenster, das wie Resolve in Dual
// Screen Ziehen annimmt. Links oben in jedem Fenster liegt die Quelle. Schreibt auf stdout, wo
// etwas fallen gelassen wurde.
#include <QtWidgets>

#include <cstdio>

namespace {

constexpr int kSourceSize = 200; // logische Pixel

class Window : public QWidget {
public:
    Window(int number, const QRect &area) : number_(number)
    {
        setWindowFlags(Qt::FramelessWindowHint);
        setAcceptDrops(true);
        setGeometry(area);
    }

protected:
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->x() > kSourceSize || event->y() > kSourceSize) {
            return;
        }
        auto *data = new QMimeData;
        data->setText("test");
        QPixmap icon(60, 30);
        icon.fill(Qt::red);

        auto *drag = new QDrag(this);
        drag->setMimeData(data);
        drag->setPixmap(icon);
        if (drag->exec(Qt::CopyAction) == Qt::IgnoreAction) {
            report("refused", QPoint());
        }
    }

    void dragEnterEvent(QDragEnterEvent *event) override { event->acceptProposedAction(); }

    void dropEvent(QDropEvent *event) override
    {
        event->acceptProposedAction();
        report("drop", mapToGlobal(event->pos()));
    }

private:
    // Position in Pixeln des X-Servers, wie xdotool sie setzt.
    void report(const char *what, QPoint pos)
    {
        const QPoint origin = geometry().topLeft();
        pos = origin + (pos - origin) * devicePixelRatioF();
        printf("%s %d %d %d\n", what, number_, pos.x(), pos.y());
        fflush(stdout);
    }

    int number_;
};

} // namespace

// Eigener Einstieg für tests/drag-host.cpp, das dieses Programm als Bibliothek lädt.
extern "C" int runDragApp(int argc, char **argv)
{
    QApplication app(argc, argv);
    int number = 0;
    for (const QScreen *screen : app.screens()) {
        (new Window(number++, screen->geometry()))->show();
    }
    puts("ready");
    fflush(stdout);
    return app.exec();
}

int main(int argc, char **argv)
{
    return runDragApp(argc, argv);
}
