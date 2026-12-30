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


#include "AngleSpinBox.h"

#include <QRegularExpression>
#include <cmath>

AngleSpinBox::AngleSpinBox (Kind kind, QWidget *parent)
    : QDoubleSpinBox (parent), kind (kind)
{
    const double limit = kind == LATITUDE ? 90 : 180;
    setDecimals (6);
    setRange (-limit, limit);
    setWrapping (kind == LONGITUDE);
    setSingleStep (1/60.0);
    setToolTip (kind == LATITUDE
            ? tr("Latitude, for example: 43°30.5'N   43 30 30 N   43.5084")
            : tr("Longitude, for example: 9°15.2'E   9 15 12 E   9.2533   -5.5 (west)"));
}

//---------------------------------------------------------------------------
QString AngleSpinBox::format (double angle, Kind kind)
{
    const long hundredths = std::lround (std::fabs (angle) * 60 * 100);     // of a minute
    const bool negative = angle < 0 && hundredths > 0;
    const long minutes = hundredths % 6000;
    return QString ("%1°%2.%3'%4")
            .arg (hundredths / 6000, kind == LATITUDE ? 2 : 3, 10, QChar ('0'))
            .arg (minutes / 100, 2, 10, QChar ('0'))
            .arg (minutes % 100, 2, 10, QChar ('0'))
            .arg (kind == LATITUDE ? (negative ? "S" : "N") : (negative ? "W" : "E"));
}

//---------------------------------------------------------------------------
double AngleSpinBox::parse (const QString &text, Kind kind, bool *ok)
{
    *ok = false;
    static const QRegularExpression number ("\\d+(?:[.,]\\d*)?|[.,]\\d+");
    static const QRegularExpression separators ("[\\s°º'’′\"”″:]");

    QString s = text.toUpper ();
    double sign = 1;
    // One letter, at the beginning or at the end. O: west in Italian, French
    // and Spanish.
    s = s.trimmed ();
    const QString positive = kind == LATITUDE ? "N" : "E";
    const QString negative = kind == LATITUDE ? "S" : "WO";
    for (bool atEnd : { true, false }) {
        if (s.isEmpty ())
            return 0;
        const QChar c = atEnd ? s.back () : s.front ();
        if (! c.isLetter ())
            continue;
        if (negative.contains (c))
            sign = -1;
        else if (! positive.contains (c))
            return 0;
        s = (atEnd ? s.chopped (1) : s.mid (1)).trimmed ();
        break;
    }
    if (s.startsWith ('-')) {
        sign = -sign;
        s = s.mid (1);
    }

    double angle = 0, unit = 1;
    int count = 0;
    bool whole = true;          // only the last number can have decimals
    QRegularExpressionMatchIterator it = number.globalMatch (s);
    while (it.hasNext ()) {
        const QString n = it.next ().captured ().replace (',', '.');
        const double value = n.toDouble ();
        if (! whole || ++count > 3 || (count > 1 && value >= 60))
            return 0;
        whole = ! n.contains ('.');
        angle += value * unit;
        unit /= 60;
    }
    s.remove (number);
    s.remove (separators);
    if (count == 0 || ! s.isEmpty () || angle > (kind == LATITUDE ? 90 : 180))
        return 0;
    *ok = true;
    return sign * angle;
}

//---------------------------------------------------------------------------
QValidator::State AngleSpinBox::validate (QString &text, int &) const
{
    bool ok = false;
    parse (text, kind, &ok);
    return ok ? QValidator::Acceptable : QValidator::Intermediate;
}
double AngleSpinBox::valueFromText (const QString &text) const
{
    bool ok = false;
    const double angle = parse (text, kind, &ok);
    return ok ? angle : value ();
}
QString AngleSpinBox::textFromValue (double value) const
{
    return format (value, kind);
}
