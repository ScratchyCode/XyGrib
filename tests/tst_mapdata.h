#ifndef TST_MAPDATA_H
#define TST_MAPDATA_H

#include <QObject>

// Downloaded map files, and the triangles the OpenGL map fills them with.
class TestMapData : public QObject
{
    Q_OBJECT

    private slots:
        void fileTableIsComplete ();
        void unpacksAGoodFile ();
        void refusesDamagedFiles_data ();
        void refusesDamagedFiles ();
        void failedInstallKeepsTheOldFile ();

        void fillsTheWholeRing_data ();
        void fillsTheWholeRing ();
};

#endif
