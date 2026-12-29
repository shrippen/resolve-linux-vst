// Ein fremdes Programm mit Qt 6, das das Preload von Resolve erbt (tests/foreign-qt-test.sh).
// Einmal mit LIBRARY als nachgebautes Qt gebaut, einmal als Programm.
#include <cstdio>

// Aufbau eines QString in Qt 6; ein leerer hat keinen Text.
struct QString {
    void *owner;
    const char16_t *text;
    long size;
};
class QIcon {};
class QVariant {};

class QComboBox {
public:
    void insertItem(int index, const QIcon &icon, const QString &text, const QVariant &data);
    int count = 0;
};

#ifdef LIBRARY
void QComboBox::insertItem(int, const QIcon &, const QString &, const QVariant &)
{
    count++;
}
#else
int main()
{
    QComboBox box;
    box.insertItem(0, {}, {nullptr, u"Hallo", 5}, {});
    box.insertItem(1, {}, {nullptr, nullptr, 0}, {});
    printf("%d\n", box.count);
}
#endif
