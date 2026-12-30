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


#ifndef PANELTOOLS_H
#define PANELTOOLS_H

#include <QColor>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QString>
#include <QStringList>
#include <initializer_list>

#include "SailRoute.h"

//---------------------------------------------------------------------------
// What the panels of the menu Sea (RoutePanel, LogbookPanel) have in common.
//---------------------------------------------------------------------------
namespace PanelTools
{
// Difference between the time zone of the program (menu Options, Units) and UTC.
qint64 zoneOffset (qint64 date);

QString angleText (double degrees);                     // 007°
QString positionText (const SailRoute::Position &p);
QString number (double value, int decimals = 1);
QString durationText (double hours);                    // 1 h 05 min
QString dayAndTime (const QDateTime &t);

QHBoxLayout *row (std::initializer_list<QWidget *> widgets);
QFormLayout *formLayout (QWidget *parent);
QLabel      *wrappedLabel (const QString &text = QString ());
QScrollArea *scrollArea (std::initializer_list<QWidget *> widgets);
// The same, over the results of a panel: it is as high as its contents, if there is room.
QScrollArea *controlsArea (std::initializer_list<QWidget *> widgets);

// Results as a scheme that can be read at a glance: "label  value", in sections with a
// title. No italics, and nothing said twice.
class Sheet
{
    public:
        enum Titles { ABOVE,            // of their section: narrow, for a panel
                      BESIDE };         // on its left: low, for what is near the mouse
        explicit Sheet (Titles titles = ABOVE) : titles (titles) {}
        void section (const QString &title);            // shown with its first row
        void row (const QString &label, const QString &value);
        void wide (const QString &text);                // over all the columns
        QString html () const;                          // empty without rows
        // White on a colour that is a warning, or black on yellow
        static QString badge (const QString &text, const QColor &color);
        static QString bold (const QString &text) {return "<b>" + text + "</b>";}
    private:
        Titles  titles;
        QString pending;                // title without rows yet
        QString rows;
        void addRow (const QStringList &cells);
};

// "Choose on the map": while it is on, the next click on the map is for it, and it
// says so. The program can turn it on too, when that place is the next one needed:
// a click on the button then finds it on already, and leaves it on.
class PickButton : public QPushButton
{
    public:
        PickButton ();
        void turnOnFirst ();            // before the user asks for it
    protected:
        void nextCheckState () override;
    private:
        bool notAskedYet = false;
};

// Keys and wheel in the fields of a panel, see eventFilter().
class FieldKeys : public QObject
{
    public:
        static void install (QWidget *panel);
    protected:
        bool eventFilter (QObject *object, QEvent *event) override;
    private:
        using QObject::QObject;
};
}

#endif
