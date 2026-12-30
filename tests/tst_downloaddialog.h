#ifndef TST_DOWNLOADDIALOG_H
#define TST_DOWNLOADDIALOG_H

#include <QObject>
#include <QStringList>

class QDialog;

// Goes through a download like a user, with files that come from tests/data.
class TestDownloadDialog : public QObject
{
    Q_OBJECT

    private slots:
        void initTestCase ();
        void cropsAfterTheDownload_data ();
        void cropsAfterTheDownload ();
        void tellsWhatTheServerDidNotHave ();
        void boxIsForServersThatCantCrop_data ();
        void boxIsForServersThatCantCrop ();
        void windowKeepsItsSize ();
        void choicesAreKeptForTheModelsThatHaveThem ();
        void takesTheRunChosen ();
        void startsWithTheChoicesOfTheLastTime ();
        void routeHasItsOwnChoices ();

        // The other window whose choices count everywhere: the units
        void unitsOfANewInstall_data ();
        void unitsOfANewInstall ();
        void unitsInTheWindow ();

    private:
        QStringList messages;       // shown to the user

        // Answers the windows that open, as they do: download saves in target.
        void answer (QDialog *dialog, bool crop, const QString &target);
};

#endif
