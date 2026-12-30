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
        void theSeaSlowsDownUpwind ();
        void bestVmgIsNeverLower ();

        void byHeading ();
        void toADestination ();
        void acrossTheDateLine ();
        void everyPointHasItsWind ();
        void tacksInTheNoGoZone ();
        void waitsWithoutWind ();
        void engineWhenTheSailsAreNotEnough ();
        void windTurnsAlongTheRoute_data ();
        void windTurnsAlongTheRoute ();
        void windTurnsWithThePlace ();
        void waypoints_data ();
        void waypoints ();
        void passesFromEveryPlace ();
        void legsTurnExactlyThere ();
        void placesOneOverTheOther ();
        void checkWaypointsAmongThePlaces ();
        void weatherMetAlongTheRoute ();
        void goingAroundTheStorm ();
        void placesStillAhead ();

        void currentCarriesTheBoat ();
        void headingAgainstTheCurrent ();
        void sailsWithTheWindOverTheWater ();
        void currentTooStrong ();
        void strongCurrentAndLittleWind ();

        void windBetweenTwoTimes ();
        void readsTheWindOfTheFile ();
        void aHoleIsNotFilled ();
        void theMapInterpolatesLikeTheRoute ();
        void whatIsBetweenTwoTimes ();
        void readsTheCurrentOfTheFile ();
        void nothingWithoutAFile ();

        void landIsInsideTheCoastlines ();
        void landLikeThatOfTheMap ();
        void landAlongTheRoute ();
        void harboursAreNotLand ();
        void damagedCoastlines ();
};

#endif
