#ifndef TST_MODELRUNS_H
#define TST_MODELRUNS_H

#include <QObject>

// Which run of a model is downloaded, and what the servers are asked to know it.
class TestModelRuns : public QObject
{
    Q_OBJECT

    private slots:
        void init ();
        void choosesTheRun_data ();
        void choosesTheRun ();
        void tellsWhenTheNextRunComes ();
        void everyModelHasItsRuns ();

        void asksTheServer ();
        void asksAgainBeforeGivingUp ();
        void refusedMeansNotThereYet ();
        void saysWhyNothingIsKnown ();
        void readsTheCatalogue ();
        void stopsInTheMiddle ();

        void downloadsTheRunTheServerHas ();
        void downloadsEvenWithoutAnAnswer ();
        void currentsAreForTheSameHours_data ();
        void currentsAreForTheSameHours ();
        void addsTheCurrentsToAnyModel ();

        void asksNoaaForTheRightData ();
        void showsTheFirstSwell ();
};

#endif
