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


#ifndef ANGLESPINBOX_H
#define ANGLESPINBOX_H

#include <QDoubleSpinBox>

//---------------------------------------------------------------------------
// Editor of a latitude or of a longitude. It shows degrees and minutes, as
// charts and GPS receivers do, and reads all the usual ways of writing them:
// 43°30.5'N   43 30 30 n   N43.5084   -9.25
//---------------------------------------------------------------------------
class AngleSpinBox : public QDoubleSpinBox
{
    Q_OBJECT

    public:
        enum Kind { LATITUDE, LONGITUDE };
        explicit AngleSpinBox (Kind kind, QWidget *parent = nullptr);

        static QString format (double angle, Kind kind);
        // ok: false when it is not an angle, or not in the limits.
        static double parse (const QString &text, Kind kind, bool *ok);

    protected:
        QValidator::State validate (QString &text, int &pos) const override;
        double valueFromText (const QString &text) const override;
        QString textFromValue (double value) const override;

    private:
        Kind kind;
};

#endif
