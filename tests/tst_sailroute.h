#ifndef TST_SAILROUTE_H
#define TST_SAILROUTE_H

#include <QObject>

// The projection of a route: places, waypoints, wind angles, estimated speeds,
// drift (SailRoute) and the wind read from the file (RouteWeather).
class TestSailRoute : public QObject
{
    Q_OBJECT

    private slots:
        void hullSpeeds ();
        void distancesAndBearings ();
        void pointsAlongTheLines ();

        void windComesFrom ();
        void pointsOfSail_data ();
        void pointsOfSail ();
        void roughBoatIsPlausible ();
        void roughBoatIsLikeTheRealOnes ();
        void adviceImprovesTheVmg ();

        void byHeading ();
        void toADestination ();
        void acrossTheDateLine ();
        void everyPointHasItsWind ();
        void tacksInTheNoGoZone ();
        void waitsWithoutWind ();
        void engineWhenTheSailsAreNotEnough ();
        void waypoints_data ();
        void waypoints ();

        void currentCarriesTheBoat ();
        void headingAgainstTheCurrent ();
        void sailsWithTheWindOverTheWater ();
        void currentTooStrong ();

        void readsTheWindOfTheFile ();
        void readsTheCurrentOfTheFile ();
        void nothingWithoutAFile ();

        void landIsInsideTheCoastlines ();
        void landLikeThatOfTheMap ();
        void landAlongTheRoute ();
        void harboursAreNotLand ();
        void damagedCoastlines ();
};

#endif
