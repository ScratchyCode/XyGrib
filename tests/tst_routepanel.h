#ifndef TST_ROUTEPANEL_H
#define TST_ROUTEPANEL_H

#include <QObject>
#include <QTemporaryDir>
#include <memory>

class GribPlot;

// The panel "Route projection", what it draws on the map, and the seabed.
class TestRoutePanel : public QObject
{
    Q_OBJECT

    private slots:
        void initTestCase ();
        void init ();

        void readsAngles_data ();
        void readsAngles ();
        void writesAngles_data ();
        void writesAngles ();
        void recommendsAModel_data ();
        void recommendsAModel ();

        void routeIsThereOnlyWithThePanel ();
        void everyChangeIsCalculated ();
        void departureThenDestination ();
        void oneClickIsEnough ();
        void kindOfRouteComesFirst ();
        void linesToTheDestination ();
        void sailsAndEngine ();
        void eachPropulsionHasItsColour ();
        void tellsWhereItCanNotKnow ();
        void warnsAboutTheLand ();
        void warnsAboutTheShoals ();
        void tellsWhereTheShoalsAreNotKnown ();
        void shoalsAreOnlyThoseOfTheRoute ();
        void isAsItWasTheLastTime ();
        void currentIsDrawnApart ();
        void tellsWhatIsUnderTheMouse ();
        void tellsTheVmgOnlyUnderSail ();
        void asksForTheWindOfTheRoute ();
        void draggingTheLineMakesAWaypoint ();
        void waypointsAreRemovedAndUndone ();
        void endsAndHeadingsAreNotDragged ();
        void comparesWithTheDirectRoute ();
        void mapGoesToTheTimeOfTheWaypoint ();
        void waypointsStayUntilAnotherRoute ();
        void bandsShowTheLimits ();

        void depthsAreInTheirPlace_data ();
        void depthsAreInTheirPlace ();
        void depthsAreAskedOnlyWhenShown ();
        void gebcoColoursTellTheDepth ();
        void gebcoCellsAreAskedOneByOne ();
        void gebcoNeedsAllItsColours ();
        void gebcoIsWhereEmodnetIsNot ();
        void gebcoIsAskedAgain ();
        void shallowIsobathsAreInTheirPlace ();
        void smallShoalsHaveTheirIsobath ();
        void nothingIsSaidWithoutANetwork ();
        void closesDuringADownload ();
        void tilesStayOnTheDisk ();
        void diskIsNotFilled ();

    private:
        std::unique_ptr<GribPlot> openWind (const QString &name = "sailing.grb") const;
};

#endif
