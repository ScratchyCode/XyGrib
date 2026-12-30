#add_subdirectory(openjpeg-2.3.0)
add_subdirectory(g2clib-1.6.0)
add_subdirectory(GUI)
add_subdirectory(util)
add_subdirectory(map)

set(XYGRIB_HDRS
Astro.h
BoardPanel.h
ColorScale.h
ColorScaleWidget.h
DataColors.h
DataDefines.h
DataMeteoAbstract.h
DataPointInfo.h
DataQString.h
DateChooser.h
DialogBoxBase.h
DialogBoxColumn.h
DialogFonts.h
DialogGraphicsParams.h
DialogLoadGRIB.h
DialogProxy.h
DialogSelectMetar.h
DialogUnits.h
DialogApiKeys.h
DialogDownloadMaps.h
FileLoader.h
FileLoaderGRIB.h
ForecastFields.h
GribCropper.h
GribProvider.h
ModelRuns.h
DepthLayer.h
GebcoGrid.h
GridCells.h
ShallowIsobaths.h
TileCache.h
Logbook.h
LogbookLayer.h
LogbookPanel.h
PanelTools.h
RouteLayer.h
MapHandles.h
LandMap.h
ShoalMap.h
RoutePanel.h
RouteWeather.h
SailRoute.h
AngleSpinBox.h
DialogAvailability.h
NoaaNomadsProvider.h
IconProvider.h
ItaliaMeteoProvider.h
IconGrid.h
GridWindow.h
DwdWaveProvider.h
EcmwfProvider.h
MeteoFranceProvider.h
Grib2Record.h
GribAnimator.h
GribPlot.h
Ensemble.h
EnsembleStore.h
Dispersion.h
EnsembleDownload.h
EnsembleDownloadBox.h
EnsemblePanel.h
DispersionPanel.h
TimeChart.h
GribFile.h
GribReader.h
GribRecord.h
GribValues.h
GriddedPlotter.h
GriddedReader.h
GriddedRecord.h
ImageWriter.h
IrregularGridded.h
IsoLine.h
LonLatGrid.h
LongTaskMessage.h
LongTaskProgress.h
MainWindow.h
MapDrawer.h
map/EarCut.h
MapGLCanvas.h
MenuBar.h
Metar.h
MeteoTable.h
MeteoTableWidget.h
MeteotableOptionsDialog.h
RegularGridded.h
RegularGriddedPlot.h
SkewT.h
Stylesheet.h
Terrain.h
Therm.h
#Version.h
)

set(XYGRIB_SRCS
Astro.cpp
BoardPanel.cpp
ColorScale.cpp
ColorScaleWidget.cpp
DataColors.cpp
DataMeteoAbstract.cpp
DataPointInfo.cpp
DataQString.cpp
DateChooser.cpp
DialogBoxColumn.cpp
DialogFonts.cpp
DialogGraphicsParams.cpp
DialogLoadGRIB.cpp
DialogProxy.cpp
DialogSelectMetar.cpp
DialogUnits.cpp
DialogApiKeys.cpp
DialogDownloadMaps.cpp
MapDataFiles.cpp
FileLoaderGRIB.cpp
ForecastFields.cpp
GribCropper.cpp
GribProvider.cpp
ModelRuns.cpp
DepthLayer.cpp
GebcoGrid.cpp
ShallowIsobaths.cpp
TileCache.cpp
Logbook.cpp
LogbookLayer.cpp
LogbookPanel.cpp
PanelTools.cpp
RouteLayer.cpp
LandMap.cpp
ShoalMap.cpp
RoutePanel.cpp
RouteWeather.cpp
SailRoute.cpp
AngleSpinBox.cpp
DialogAvailability.cpp
NoaaNomadsProvider.cpp
IconProvider.cpp
ItaliaMeteoProvider.cpp
IconGrid.cpp
DwdWaveProvider.cpp
EcmwfProvider.cpp
MeteoFranceProvider.cpp
Grib2Record.cpp
GribAnimator.cpp
GribPlot.cpp
Ensemble.cpp
EnsembleStore.cpp
Dispersion.cpp
EnsembleDownload.cpp
EnsembleDownloadBox.cpp
EnsemblePanel.cpp
DispersionPanel.cpp
EnsembleLayer.cpp
TimeChart.cpp
GribFile.cpp
GribReader.cpp
GribRecord.cpp
GribValues.cpp
GriddedPlotter.cpp
GriddedReader.cpp
GriddedRecord.cpp
ImageWriter.cpp
IrregularGridded.cpp
IsoLine.cpp
LonLatGrid.cpp
LongTaskMessage.cpp
LongTaskProgress.cpp
MainWindow.cpp
MapDrawer.cpp
MapsLoading.cpp
map/EarCut.cpp
MapGLCanvas.cpp
MenuBar.cpp
Metar.cpp
MeteoTable.cpp
MeteoTableWidget.cpp
MeteotableOptionsDialog.cpp
SkewT.cpp
SkewTWindow.cpp
Terrain.cpp
Therm.cpp
)
SET(XYGRIB_MAIN main.cpp)
IF(WIN32)
  SET(XYGRIB_MAIN ${XYGRIB_MAIN} ../data/img/resource.rc)
ENDIF()

qt_wrap_cpp(xygrib_mocs ${XYGRIB_HDRS})

# Everything but main(): shared by the application and its tests.
set(XYGRIB_LIBS g2clib gui util map ${LIBNOVA_LIBRARY} ${OPENJPEG_LIBRARIES} Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Network Qt6::Xml Qt6::PrintSupport ${BZIP2_LIBRARIES} ${ZLIB_LIBRARIES} ${PROJ_LIBRARIES} ${PNG_LIBRARIES})
add_library(xygribcore OBJECT ${XYGRIB_SRCS} ${xygrib_mocs})
target_link_libraries(xygribcore PUBLIC ${XYGRIB_LIBS})

add_executable(${CMAKE_PROJECT_NAME} WIN32 MACOSX_BUNDLE ${XYGRIB_MAIN} $<TARGET_OBJECTS:xygribcore>)

install(TARGETS
    ${CMAKE_PROJECT_NAME}
    BUNDLE DESTINATION ${PREFIX_BIN} RUNTIME DESTINATION ${PREFIX_BIN} PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/util)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/map ${MAP_GENERATED_HEADERS})
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/GUI ${GUI_GENERATED_HEADERS})

target_link_libraries(${CMAKE_PROJECT_NAME} ${XYGRIB_LIBS})

# Sanitizers, part 2/2
if ( CMAKE_VERSION VERSION_GREATER 3.4 )
  if (NOT "${ENABLE_SANITIZER}" MATCHES "none")
     target_link_libraries(${CMAKE_PROJECT_NAME} -fsanitize=${ENABLE_SANITIZER})
  endif()
endif()
