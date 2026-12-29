#ifndef TST_LOGBOOK_H
#define TST_LOGBOOK_H

#include <QObject>

// The logbook: what it calculates from the fixes, its file, and the panel.
class TestLogbook : public QObject
{
    Q_OBJECT

    private slots:
        void initTestCase ();
        void init ();

        void driftIsTheCurrent ();
        void compassAndMilesOfTheLog ();
        void leewayIsWhatTheForecastDoesNotExplain ();
        void windwardIsNotLeeway ();
        void noSideWithTheWindAhead ();
        void withoutALog ();
        void acrossTheDateLine ();
        void twoTacksTellCurrentFromLeeway ();
        void sameTackTellsNothing ();
        void aCurrentThatChangesIsNotHidden ();
        void steersAgainstTheCurrent_data ();
        void steersAgainstTheCurrent ();
        void steeringArrives ();
        void currentStrongerThanTheBoat ();
        void offTheLine ();
        void passagesAreApart ();
        void efficiencyIsThatOfTheBoat ();
        void averageOfTheForecast ();

        void fileIsReadAsWritten ();
        void fileOfASpreadsheet ();
        void damagedLinesAreKept ();
        void forecastStaysWithItsLeg ();
        void removingAStart ();
        void twoProgramsAtTheSameTime ();
        void notWrittenIsNotChanged ();

        void panelSavesAFix ();
        void panelRefusesWhatIsMissing ();
        void panelChangesAFix ();
        void panelTellsWhatToSteer ();
        void panelComparesWithTheForecast ();
        void routeStartsFromTheLastFix ();
        void isDrawnOnlyWithThePanel ();
};

#endif
