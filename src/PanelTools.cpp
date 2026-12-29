/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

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
#include <QDateTime>
#include <QEvent>
#include <QKeyEvent>
#include <QLocale>
#include <QScrollBar>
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
    form->setVerticalSpacing (4);
    form->setHorizontalSpacing (6);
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

QScrollArea *scrollArea (std::initializer_list<QWidget *> widgets)
{
    auto *contents = new QWidget;
    auto *lay = new QVBoxLayout (contents);
    lay->setContentsMargins (4, 4, 4, 4);
    lay->setSpacing (6);
    for (QWidget *w : widgets)
        lay->addWidget (w);
    lay->addStretch (1);
    auto *area = new QScrollArea;
    area->setFrameShape (QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    area->setWidgetResizable (true);
    area->setWidget (contents);
    contents->setAutoFillBackground (false);        // that of the panel
    area->setMinimumWidth (contents->minimumSizeHint ().width ()
                           + area->verticalScrollBar ()->sizeHint ().width ());
    return area;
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
