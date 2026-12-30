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

#ifndef DIALOGAVAILABILITY_H
#define DIALOGAVAILABILITY_H

#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>

#include "ModelRuns.h"

class QNetworkAccessManager;

//---------------------------------------------------------------------------
// Which runs of each model can be downloaded now, from which time, and when
// the next one is expected. One of them can be chosen for the download.
//---------------------------------------------------------------------------
class DialogAvailability : public QDialog
{ Q_OBJECT
    public:
        // selected: the models of the download window, shown first
        DialogAvailability (QNetworkAccessManager *manager,
                            const QStringList& selected, QWidget *parent);

        // The choice made, when the dialog was accepted: a model, and the run
        // as in GribRequestParams::cycle.
        QString chosenModel () const {return model;}
        QString chosenCycle () const {return cycle;}

        // "Mon 28 Dec 06:00 UTC": the runs are always named in UTC...
        static QString runName (const QDateTime& run);
        // ...and the other times are in the time zone of the program.
        static QString localTime (const QDateTime& time);

    private slots:
        void refresh ();
        void modelChecked (const QString& model, const QString& error);
        void allChecked ();
        void selectionChanged ();
        void useSelected ();

    private:
        QTreeWidgetItem * rowOf (const QString& model) const;
        static void clearRow (QTreeWidgetItem *row);
        void showRuns (const QString& model, QTreeWidgetItem *row);
        void showState ();
        static QString forecastText (int lastHour);
        static QString nextRunText (const ModelRun& next);

        RunChecker  *checker;
        QTreeWidget *tree;
        QLabel      *lbState;
        QPushButton *btRefresh;
        QPushButton *btUse;
        QStringList  selected;
        int          nbChecked;
        QString      model;
        QString      cycle;
};

#endif
