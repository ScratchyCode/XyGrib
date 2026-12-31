#ifndef TST_RENDERING_H
#define TST_RENDERING_H

#include <QImage>
#include <QObject>
#include <QTemporaryDir>
#include <memory>

class GshhsReader;
class Projection;
class Terrain;

// Draws a small synthetic forecast (data/global.grb) and looks at the map.
class TestRendering : public QObject
{
    Q_OBJECT

    public:
        TestRendering ();
        ~TestRendering () override;

    private slots:
        void initTestCase ();
        void init ();
        void cleanup ();

        void projectionsPlacePoints_data ();
        void projectionsPlacePoints ();
        void scaleStaysWithTheUser_data ();
        void scaleStaysWithTheUser ();
        void placesDoNotDependOnOldMemory ();
        void wheelNeverJumps ();
        void placeIsWrittenWhenTheMapStops ();
        void startsWithTheMapOfTheLastTime_data ();
        void startsWithTheMapOfTheLastTime ();
        void areaIsShownWhole_data ();
        void areaIsShownWhole ();
        void valuesAcrossGreenwich ();
        void isobarsAcrossGreenwich ();
        void isobarStepFollowsTheScale ();
        void coloursCoverTheWholeWorld_data ();
        void coloursCoverTheWholeWorld ();
        void mapUsesEveryPixelOfTheScreen ();
        void openGLMatchesRaster_data ();
        void openGLMatchesRaster ();
        void depthsGoWithTheWeather_data ();
        void depthsGoWithTheWeather ();

        void handlesComeBeforeTheMap ();
        void tableClosesWithItsFile_data ();
        void tableClosesWithItsFile ();
        void optionsOfTheMapWithoutAFile ();
        void animationIsNotDisturbed ();

    private:
        // The map as the user sees it, in device pixels.
        QImage shot (bool openGL);
        void   view (double lon, double lat, double scale);
        void   useProjection (int id);
        void   openForecast ();

        std::unique_ptr<Projection> proj;
        std::unique_ptr<Terrain>    map;
        std::shared_ptr<GshhsReader> gshhs;
};

#endif
