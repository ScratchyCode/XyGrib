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


#include "EnsembleDownloadBox.h"

#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>
#include <algorithm>
#include <numeric>

#include "PanelTools.h"

using namespace PanelTools;

static QString megabytes (qint64 bytes)
{
    const double mb = double (bytes) / 1e6;
    return number (mb, mb < 10 ? 1 : 0);
}

//---------------------------------------------------------------------------
EnsembleDownloadBox::EnsembleDownloadBox (EnsembleDownload *download)
    : QGroupBox (tr ("Data")), download (download)
{
    lbRun = wrappedLabel ();
    lbSize = wrappedLabel ();
    lbProblems = wrappedLabel ();
    btGenerate = new QPushButton;
    btGenerate->setDefault (true);
    progress = new QProgressBar;
    progress->setTextVisible (true);

    auto *layout = new QVBoxLayout (this);
    layout->addWidget (lbRun);
    layout->addWidget (lbSize);
    layout->addWidget (btGenerate);
    layout->addWidget (progress);
    layout->addWidget (lbProblems);

    connect (btGenerate, &QPushButton::clicked, this, [this] {
        if (this->download->isRunning ())
            this->download->cancel ();
        else if (request)
            this->download->start (*request);
    });
    connect (download, &EnsembleDownload::runKnown, this, &EnsembleDownloadBox::update);
    connect (download, &EnsembleDownload::progress, this, &EnsembleDownloadBox::showProgress);
    connect (download, &EnsembleDownload::finished, this, [this] (bool complete) {
        isLastCancelled = ! complete;
        update ();
        emit fieldsArrived ();
    });
    update ();
}

QString EnsembleDownloadBox::runText (const QDateTime &run)
{
    return run.toUTC ().toString ("dd/MM/yyyy HH") + " UTC";
}

void EnsembleDownloadBox::setRequest (const std::optional<EnsembleDownload::Request> &newRequest,
                                      const QString &why)
{
    request = newRequest;
    whyNot = why;
    update ();
}

//---------------------------------------------------------------------------
void EnsembleDownloadBox::showProgress (int done, int total, qint64 bytes)
{
    if (! progress->isVisibleTo (this))
        update ();
    progress->setRange (0, total);          // (0: it is still looking for the run)
    progress->setValue (done);
    progress->setFormat (total > 0 ? tr ("%1 of %2 files, %3 MB").arg (done).arg (total)
                                                                .arg (megabytes (bytes))
                                   : QString ());
    // the charts grow while the fields arrive
    if (done == 0)
        sinceArrived.start ();
    else if (sinceArrived.hasExpired (2000)) {
        sinceArrived.start ();
        emit fieldsArrived ();
    }
}

void EnsembleDownloadBox::update ()
{
    const bool isRunning = download->isRunning ();
    progress->setVisible (isRunning);
    btGenerate->setText (isRunning ? tr ("Cancel") : tr ("Generate"));

    const QStringList problems = isRunning ? QStringList () : download->problems ();
    lbProblems->setVisible (! problems.isEmpty () || (isLastCancelled && ! isRunning));
    lbProblems->setText (! problems.isEmpty () ? problems.join ("\n")
                                    : tr ("Cancelled: what had already arrived is kept."));

    if (! request) {
        lbRun->setVisible (false);
        lbSize->setText (whyNot);
        btGenerate->setEnabled (isRunning);
        return;
    }
    const QDateTime run = download->commonRun (EnsembleDownload::modelsFor (request->area));
    lbRun->setVisible (run.isValid () || download->isLookingForRun ());
    lbRun->setText (run.isValid ()
        ? tr ("Last run of all these models: <b>%1</b>").arg (runText (run))
        : tr ("Looking for the last run that all the models have..."));
    const std::vector<qint64> sizes = download->missingBytes (*request);
    const qint64 all = std::accumulate (sizes.begin (), sizes.end (), qint64 (0));
    QStringList parts;
    for (size_t k = 0; k < sizes.size (); k++)
        if (sizes [k] > 0)
            parts << QString ("%1 %2").arg (Ensemble::models () [k].name, megabytes (sizes [k]));
    lbSize->setText (! run.isValid () ? QString ()
        : all == 0 ? tr ("Nothing to download: the data are already here.")
        : tr ("To download: <b>about %1 MB</b> (%2)").arg (megabytes (all), parts.join (", ")));
    lbSize->setVisible (! lbSize->text ().isEmpty () && ! isRunning);
    btGenerate->setEnabled (isRunning || ! run.isValid () || all > 0);
}
