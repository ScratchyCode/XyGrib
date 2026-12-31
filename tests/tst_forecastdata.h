#ifndef TST_FORECASTDATA_H
#define TST_FORECASTDATA_H

#include <QObject>

// The data of ICON-EU and ICON-2I: what is asked to the servers, and what is
// read from the files.
class TestForecastData : public QObject
{
    Q_OBJECT

    private slots:
        void initTestCase ();

        void iconEuUrls_data ();
        void iconEuUrls ();
        void iconEuHours ();
        void icon2iUrls_data ();
        void icon2iUrls ();
        void nothingUnknownIsOffered ();
        void sizeEstimates ();

        void readsIcon2iFields_data ();
        void readsIcon2iFields ();
        void missingValuesStayMissing ();
        void readsWaves_data ();
        void readsWaves ();
        void readsEcmwf ();
        void weatherCodesAreNotMixed ();
        void everyWeatherCodeHasAName ();

        void keepsTheHoursSelected_data ();
        void keepsTheHoursSelected ();
        void damagedFilesAreLeftAlone ();
        void damagedRecordsAreNotRead_data ();
        void damagedRecordsAreNotRead ();
        void damagedMessagesDoNoHarm ();
        void everyPackingIsRead ();
        void everyScanningOrderIsRead_data ();
        void everyScanningOrderIsRead ();
        void downloadsAndJoinsTheFiles ();
        void downloadSaysWhenThereIsNothing ();
        void incompleteFilesAreAskedAgain ();

        void largeFilesFitInMemory ();
        void worldStaysClosedWhenThinned ();
        void dryAirHasADewPoint ();
        void dayStartsInTheChosenTimeZone_data ();
        void dayStartsInTheChosenTimeZone ();
        void writtenNumbersAreTheNearest ();
        void nativeGridKeepsItsDetail ();
        void globalNativeGridKeepsItsDetail ();
        void nativeGridFitsInMemory ();
        void nativeGridEndsWithTheData ();

        void cropKeepsTheValues_data ();
        void cropKeepsTheValues ();
        void cropOfANativeGridIsInItsPlace ();
        void cropMakesNoFileInVain_data ();
        void cropMakesNoFileInVain ();
        void cropCanBeStopped ();
        void cropSkipsWhatIsDamaged ();
};

#endif
