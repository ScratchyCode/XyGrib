/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2026 - Pietro Squilla - https://github.com/ScratchyCode/XyGrib

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/


#include "PanelTools.h"

#include <QAbstractSpinBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QEvent>
#include <QKeyEvent>
#include <QLocale>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

#include "AngleSpinBox.h"
#include "Util.h"

namespace PanelTools
{

//---------------------------------------------------------------------------
// Difference between the time zone of the program (menu Options, Units) and
// UTC, in seconds.
//---------------------------------------------------------------------------
qint64 zoneOffset (qint64 date)
{
    const QDateTime t = Util::applyTimeZone (time_t (date));
    return QDateTime (t.date (), t.time (), Qt::UTC).toSecsSinceEpoch () - date;
}

//---------------------------------------------------------------------------
QString angleText (double degrees)          // 007°
{
    return QString ("%1°").arg (int (std::lround (degrees)) % 360, 3, 10, QChar ('0'));
}
QString positionText (const SailRoute::Position &p)
{
    return AngleSpinBox::format (p.lat, AngleSpinBox::LATITUDE) + " "
         + AngleSpinBox::format (SailRoute::normalized180 (p.lon), AngleSpinBox::LONGITUDE);
}
QString number (double value, int decimals)
{
    return QLocale ().toString (value, 'f', decimals);
}
QString durationText (double hours)         // 1 h 05 min
{
    const int minutes = int (std::lround (hours * 60));
    if (minutes < 60)
        return QString ("%1 min").arg (minutes);
    if (minutes % 60 == 0)
        return QString ("%1 h").arg (minutes / 60);
    return QString ("%1 h %2 min").arg (minutes / 60).arg (minutes % 60, 2, 10, QChar ('0'));
}
QString dayAndTime (const QDateTime &t)
{
    return QLocale ().toString (t, "ddd d MMM hh:mm");
}

QHBoxLayout *row (std::initializer_list<QWidget *> widgets)
{
    auto *lay = new QHBoxLayout;
    lay->setContentsMargins (0, 0, 0, 0);
    lay->setSpacing (4);
    for (QWidget *w : widgets)
        lay->addWidget (w);
    return lay;
}

QFormLayout *formLayout (QWidget *parent)
{
    auto *form = new QFormLayout (parent);
    form->setContentsMargins (6, 4, 6, 4);
    form->setVerticalSpacing (6);
    form->setHorizontalSpacing (8);
    form->setFieldGrowthPolicy (QFormLayout::AllNonFixedFieldsGrow);
    return form;
}

QLabel *wrappedLabel (const QString &text)
{
    auto *label = new QLabel (text);
    label->setWordWrap (true);
    label->setTextInteractionFlags (Qt::TextSelectableByMouse);
    return label;
}

// As wide as its contents, that can only scroll up and down: also after a change of the
// size of the text.
class PanelArea : public QScrollArea
{
    public:
        void showWholeWidth ()
        {
            setMinimumWidth (widget ()->minimumSizeHint ().width ()
                             + verticalScrollBar ()->sizeHint ().width ());
        }
        bool isWhole = false;               // see controlsArea ()
        QSize sizeHint () const override
        {
            QSize size = QScrollArea::sizeHint ();
            if (isWhole && widget ())
                size.setHeight (widget ()->hasHeightForWidth ()
                                    ? widget ()->heightForWidth (viewport ()->width ())
                                    : widget ()->sizeHint ().height ());
            return size;
        }
    protected:
        bool eventFilter (QObject *object, QEvent *event) override
        {
            // What is hidden takes its new font only when it is shown
            if (object == widget () && (event->type () == QEvent::FontChange
                                        || event->type () == QEvent::Show))
                QTimer::singleShot (0, this, [this] {showWholeWidth ();});
            if (isWhole && object == widget () && (event->type () == QEvent::LayoutRequest
                                                   || event->type () == QEvent::Resize))
                updateGeometry ();
            return QScrollArea::eventFilter (object, event);
        }
};
QScrollArea *scrollArea (std::initializer_list<QWidget *> widgets)
{
    auto *contents = new QWidget;
    auto *lay = new QVBoxLayout (contents);
    lay->setContentsMargins (4, 4, 4, 4);
    lay->setSpacing (6);
    for (QWidget *w : widgets)
        lay->addWidget (w);
    lay->addStretch (1);
    auto *area = new PanelArea;
    area->setFrameShape (QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    area->setWidgetResizable (true);
    area->setWidget (contents);
    contents->setAutoFillBackground (false);        // that of the panel
    area->showWholeWidth ();
    return area;
}
QScrollArea *controlsArea (std::initializer_list<QWidget *> widgets)
{
    auto *area = static_cast<PanelArea *> (scrollArea (widgets));
    area->isWhole = true;
    area->setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Maximum);
    return area;
}

//---------------------------------------------------------------------------
QString Sheet::badge (const QString &text, const QColor &color)
{
    return QString ("<b style='background-color:%1; color:%2'>&nbsp;\u26a0 %3&nbsp;</b>")
                .arg (color.name (), qGray (color.rgb ()) > 150 ? "#000000" : "#ffffff", text);
}
void Sheet::section (const QString &title)
{
    pending = title;
}
void Sheet::row (const QString &label, const QString &value)
{
    addRow ({label, value});
}
void Sheet::wide (const QString &text)
{
    addRow ({text});
}
void Sheet::addRow (const QStringList &cells)
{
    const bool isDark = Util::isDarkSkin ();
    const QString title = pending.isEmpty () ? QString ()
            : QString ("<b style='color:%1'>%2</b>").arg (Util::titleColor (), pending);
    // A line over the first row of a section
    const QString style = pending.isEmpty () ? "padding:1px 12px 1px 0px"
            : QString ("padding:4px 12px 1px 0px; border-top:1px solid ") + (isDark ? "#9a9a9a" : "#a8a8a8");
    const auto cell = [&] (const QString &text, int columns = 1) {
        return QString ("<td colspan='%1' style='%2'>").arg (columns).arg (style) + text + "</td>";
    };
    if (titles == ABOVE && ! title.isEmpty ())
        rows += "<tr><td colspan='2' style='padding:9px 0px 2px 0px'>" + title + "</td></tr>";
    rows += "<tr>" + (titles == BESIDE ? cell (title) : QString ());
    for (const QString &text : cells)
        rows += cell (text, 3 - int (cells.size ()));
    rows += "</tr>";
    pending.clear ();
}
QString Sheet::html () const
{
    return rows.isEmpty () ? rows : "<table cellspacing='0' cellpadding='0'>" + rows + "</table>";
}

//---------------------------------------------------------------------------
PickButton::PickButton ()
{
    const auto showText = [this] (bool on) {
        setText (on ? QCoreApplication::translate ("PickButton", "Click on the map")
                    : QCoreApplication::translate ("PickButton", "Choose on the map"));
    };
    setCheckable (true);
    showText (false);
    connect (this, &QPushButton::toggled, this, [this, showText] (bool on) {
        showText (on);
        if (! on)
            notAskedYet = false;
    });
}
void PickButton::turnOnFirst ()
{
    notAskedYet = ! isChecked ();
    setChecked (true);
}
void PickButton::nextCheckState ()              // clicked
{
    if (notAskedYet)
        notAskedYet = false;
    else
        QPushButton::nextCheckState ();
}

//---------------------------------------------------------------------------
// The menus have shortcuts without Ctrl (the arrows move the map): in a field,
// those keys are for the field. And the wheel scrolls the panel, it does not
// change the values that happen to be under the mouse.
//---------------------------------------------------------------------------
bool FieldKeys::eventFilter (QObject *object, QEvent *event)
{
    if (event->type () == QEvent::ShortcutOverride) {
        const auto *key = static_cast<QKeyEvent *> (event);
        if (! (key->modifiers () & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            event->accept ();
            return true;
        }
    }
    else if (event->type () == QEvent::Wheel) {
        const auto *w = qobject_cast<QWidget *> (object);
        if (w && ! w->hasFocus ()) {
            event->ignore ();
            return true;
        }
    }
    return QObject::eventFilter (object, event);
}

void FieldKeys::install (QWidget *panel)
{
    auto *filter = new FieldKeys (panel);
    for (QWidget *w : panel->findChildren<QWidget *> ())
        if (qobject_cast<QAbstractSpinBox *> (w) || qobject_cast<QComboBox *> (w)
                                                 || qobject_cast<QLineEdit *> (w)) {
            if (! qobject_cast<QLineEdit *> (w))
                w->setFocusPolicy (Qt::StrongFocus);
            w->installEventFilter (filter);
        }
}

} // namespace PanelTools
