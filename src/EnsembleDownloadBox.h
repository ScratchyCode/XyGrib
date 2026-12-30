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


#ifndef ENSEMBLEDOWNLOADBOX_H
#define ENSEMBLEDOWNLOADBOX_H

#include <QElapsedTimer>
#include <QGroupBox>
#include <optional>

#include "EnsembleDownload.h"

class QLabel;
class QProgressBar;
class QPushButton;

//---------------------------------------------------------------------------
// The part of the panels of the menu Ensemble that downloads: which run, how many MB,
// "Generate", the progress. The panels share the same download and the same fields.
//---------------------------------------------------------------------------
class EnsembleDownloadBox : public QGroupBox
{
    Q_OBJECT

    public:
        explicit EnsembleDownloadBox (EnsembleDownload *download);
        // What the panel shows; nothing: the choices are not complete, and why.
        void setRequest (const std::optional<EnsembleDownload::Request> &newRequest,
                         const QString &whyNot = QString ());
        // 30/12 12 UTC
        static QString runText (const QDateTime &run);

    signals:
        void fieldsArrived ();          // some, or all: the charts can be drawn again

    private:
        EnsembleDownload *download;
        std::optional<EnsembleDownload::Request> request;
        QString       whyNot;
        QLabel       *lbRun, *lbSize, *lbProblems;
        QPushButton  *btGenerate;
        QProgressBar *progress;
        bool          isLastCancelled = false;
        QElapsedTimer sinceArrived;             // since fieldsArrived ()

        void update ();
        void showProgress (int done, int total, qint64 bytes);
};

#endif
