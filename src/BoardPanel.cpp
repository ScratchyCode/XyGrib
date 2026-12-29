/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/

#include <QMouseEvent>

#include "BoardPanel.h"
#include "ForecastFields.h"
#include "Font.h"
#include "DataQString.h"

//=====================================================================
void BoardPanel::showPosition (double x, double y)
{
    if (cellPosition->isVisible()) {
        lbLon.setText (Util::formatLongitude(x));
        lbLat.setText (Util::formatLatitude (y));
    }
}
//-----------------------------------------------------
void BoardPanel::clearPosition ()
{
    if (cellPosition->isVisible()) {
        lbLon.setText ("");
        lbLat.setText ("");
    }
}
//-----------------------------------------------------
void BoardPanel::showDataPointInfo (
                        const DataPointInfo &pf, const Altitude &windAlt)
{
    QString s;
    if (pf.isOk())
        showPosition (pf.x, pf.y);
    else
        clearPosition ();
    if (cellWind->isVisible()) {
        if (windAlt.levelType != LV_TYPE_NOT_DEFINED) {
            lbWindTitle.setText (tr("Wind")+"\n"+ AltitudeStr::toStringShort (windAlt));
        }
        else {
            lbWindTitle.setText (tr("Wind")+"\n");
        }
        lbWindDir.setText("");
        lbWindSpeed.setText("");
        lbWindBf.setText("");
        float v, dir;
        if (pf.getWindValues (windAlt, &v, &dir)) {
            lbWindDir.setText (QString::asprintf("%.0f ", dir)+tr("°"));
            lbWindBf.setText  (QString::asprintf("%2d ", Util::msToBeaufort(v))+tr("Bf"));
            lbWindSpeed.setText (Util::formatSpeed_Wind(v) );
        }
        else {
            lbWindDir.setText ("");
            lbWindBf.setText  ("");
            lbWindSpeed.setText ("");
        }
    }
    //------------------------------------------------------------
    if (cellCurrent->isVisible()) {
        float v, dir;
        if (pf.getCurrentValues (&v, &dir)) {
            lbCurrentDir.setText (QString::asprintf("%.0f ", dir)+tr("°"));
            lbCurrentSpeed.setText (Util::formatSpeed_Current(v) );
        }
        else {
            lbCurrentDir.setText ("");
            lbCurrentSpeed.setText ("");
        }
    }
    //------------------------------------------------------------
    if (cellPressure->isVisible()) {
        if (pf.hasPressureMSL())
            lbPres.setText (Util::formatPressure (pf.pressureMSL));
        else
            lbPres.setText("");
    }
    if (cellGust->isVisible()) {
        if (pf.hasGUSTsfc())
            lbGUSTsfc.setText (Util::formatSpeed_Wind (pf.GUSTsfc));
        else
            lbGUSTsfc.setText("");
    }
    if (cellRain->isVisible()) {
        if (pf.hasRain())
            lbRain.setText (Util::formatRain (pf.rain));
        else
            lbRain.setText("");
    }
    if (cellTemp->isVisible()) {
        if (pf.tempAltitude.levelType != LV_TYPE_NOT_DEFINED) {
            lbTempTitle.setText (tr("Temperature")+" ("+AltitudeStr::toStringShort (pf.tempAltitude)+")");
            lastDefinedTempAltitude = pf.tempAltitude;
        }
        else {
            if (lastDefinedTempAltitude.levelType != LV_TYPE_NOT_DEFINED)
                lbTempTitle.setText (tr("Temperature")+" ("+AltitudeStr::toStringShort (lastDefinedTempAltitude)+")");
            else
                lbTempTitle.setText (tr("Temperature"));
        }
        if (pf.hasTemp())
            lbTemp.setText (Util::formatTemperature(pf.temp));
        else
            lbTemp.setText("");
    }
    if (cellTempMinMax->isVisible()) {
        if (pf.hasTempMin())
            lbTempMin.setText(Util::formatTemperature(pf.tempMin));
        else
            lbTempMin.setText("");
        if (pf.hasTempMax())
            lbTempMax.setText(Util::formatTemperature(pf.tempMax));
        else
            lbTempMax.setText("");
    }
    if (cellClouds->isVisible()) {
        if (pf.hasCloudTotal())
            lbCloud.setText(Util::formatPercentValue(pf.cloudTotal));
        else
            lbCloud.setText("");
    }
    if (cellCloudLayers->isVisible()) {
        auto layer = [] (float v) {
            return GribDataIsDef(v) ? QString::number (qRound (v)) : QString ("-");
        };
        if (pf.hasCloudLayers)
            lbCloudLayers.setText (layer (pf.cloudLow) + " / " + layer (pf.cloudMid)
                                    + " / " + layer (pf.cloudHigh) + " %");
        else
            lbCloudLayers.setText("");
    }
    for (const FieldRow &row : fieldRows)
        if (row.cell->isVisible())
            row.value->setText (ForecastFields::format (
                                    ForecastFields::all().at(row.index).code(),
                                    pf.getFieldValue (row.index)));

    if (cellHumidRel->isVisible()) {
        if (pf.hasHumidRel())
            lbHumid.setText(Util::formatPercentValue(pf.humidRel));
        else
            lbHumid.setText("");
    }
    if (cellDewPoint->isVisible()) {
        if (pf.hasDewPoint())
            lbDewPoint.setText(Util::formatTemperature(pf.dewPoint));
        else
            lbDewPoint.setText("");
    }
    if (cellWaterTemp->isVisible()) {
        if (pf.hasWaterTemp())
            lbWaterTemp.setText(Util::formatTemperature(pf.waterTemp));
        else
            lbWaterTemp.setText("");
    }
    if (cellIsotherm0->isVisible()) {
        if (pf.hasIsotherm0HGT())
            lbIsotherm0HGT.setText(Util::formatIsotherm0HGT(pf.isotherm0HGT));
        else
            lbIsotherm0HGT.setText("");
    }
    if (cellSnowDepth->isVisible()) {
        if (pf.hasSnowDepth())
            lbSnowDepth.setText(Util::formatSnowDepth(pf.snowDepth));
        else
            lbSnowDepth.setText("");
    }
    if (cellCAPECIN->isVisible()) {
        if (pf.hasCAPEsfc())
            lbCAPEsfc.setText (Util::formatCAPEsfc (pf.CAPEsfc, false));
        else
            lbCAPEsfc.setText("");
        if (pf.hasCINsfc())
            lbCINsfc.setText (Util::formatCAPEsfc (pf.CINsfc, false));
        else
            lbCINsfc.setText("");
    }
    // added by david
    if (cellReflect->isVisible()) {
        if (pf.hasCompReflect())
            lbReflect.setText(Util::formatReflect(pf.compReflect));
        else
            lbReflect.setText("");
    }

    //------------------------------------------------
    // Data in altitude
    //------------------------------------------------
    if (cellAltitude->isVisible()) {
        if (pf.hasAltitudeData) {
            QString sv[GEOPOTsize];
            QString shpa, sgeopot, stemp, shumidrel, sthetae;
            for (int i=0; i<GEOPOTsize; i++)
            {
                shpa = QString::asprintf("%4d", GEOPOThgt(i));
                if (GribDataIsDef(pf.hGeopot[i])) {
                    sgeopot = QString("%1")
                            .arg(Util::formatGeopotAltitude (pf.hGeopot[i],true), 9);
                }
                else
                    sgeopot = QString("%1").arg(" ", 9);
                
                if (GribDataIsDef(pf.hTemp[i])) {
                    stemp = QString("%1")
                            .arg(Util::formatTemperature (pf.hTemp[i],true), 7);
                }
                else
                    stemp = QString("%1").arg(" ", 7);
                
                if (GribDataIsDef(pf.hHumidRel[i])) {
                    shumidrel = QString("%1%")
                            .arg(Util::formatPercentValue (pf.hHumidRel[i],false), 3);
                }
                else
                    shumidrel = QString("%1").arg(" ", 4);
                
                if (GribDataIsDef(pf.hThetae[i])) {
                    sthetae = QString("%1")
                            .arg(Util::formatTemperature (pf.hThetae[i],true), 7);
                }
                else
                    sthetae = QString("%1").arg(" ", 7);
                
                sv[i] = QString("%1 %2 %3 %4 %5")
                                    .arg(shpa).arg(sgeopot).arg(stemp).arg(shumidrel).arg(sthetae);

                if (i>0 && GribDataIsDef(pf.hThetae[i]) && GribDataIsDef(pf.hThetae[i-1])) {
                    QString delta;
                    delta = QString::asprintf(" (%+.1f)", pf.hThetae[i]-pf.hThetae[i-1]);
                    sv[i] += delta;
                }
            }
            lbAltTitle.setText(" hPa   altitude   temp  rh    θe");
            for (int i=0; i<GEOPOTsize; i++)
                lbLevel[i].setText (sv[i]);
        }
        else {
            lbAltTitle.setText("");
            for (QLabel &label : lbLevel)
                label.setText("");
        }
    }
    //------------------------------------------------
    // Waves
    //------------------------------------------------
    if (cellWaves->isVisible()) {
        lbWaves_sig.setText (formatWave(tr("sig  :","Tr: VERY SHORT TAG, same size as 'swell' translation: significant"),pf.wave_sig_ht, pf.wave_dir, pf.wave_per));
        lbWaves_max.setText (formatWave(tr("max  :","Tr: VERY SHORT TAG, same size as 'swell' translation: maximum"),pf.wave_max_ht, pf.wave_max_dir, pf.wave_max_per));
        lbWaves_swl.setText (formatWave(tr("swell:","Tr: VERY SHORT TAG: swell"),pf.wave_swl_ht, pf.wave_swl_dir, pf.wave_swl_per));
        lbWaves_wnd.setText (formatWave(tr("wind :","Tr: VERY SHORT TAG, same size as 'swell' translation: wind"),pf.wave_wnd_ht, pf.wave_wnd_dir, pf.wave_wnd_per));
        
        lbWaves_pri.setText (formatWave(tr("prim :","Tr: VERY SHORT TAG, same size as 'swell' translation: primary"),GRIB_NOTDEF, pf.wave_pr_dir, pf.wave_pr_per));
        lbWaves_sec.setText (formatWave(tr("scdy :","Tr: VERY SHORT TAG, same size as 'swell' translation: secondary"),GRIB_NOTDEF, pf.wave_scdy_dir, pf.wave_scdy_per));
        
        QString s;
        if (GribDataIsDef(pf.wave_wcap_prbl)) {
            s = tr("whitecap (prob)","Tr: SHORT TAG")+QString(": %1").arg(Util::formatWhiteCap (pf.wave_wcap_prbl,true));
        }
        else
            s = tr("whitecap (prob)","Tr: SHORT TAG")+": ";
        lbWaves_wcap.setText (s);
    }

}
//===================================================================================
QString BoardPanel::formatWave (const QString &title, float ht, float dir, float per)
{
    QString r = title;
    
    QString s;
    if (GribDataIsDef(ht))
        s = QString::asprintf(" %5.2fm", ht);
    else
        s = QString::asprintf("       ");
    r += s;
    if (GribDataIsDef(dir))
        s = QString::asprintf(" %+4.0f°", dir);
    else
        s = QString::asprintf("      ");
    r += s;
    if (GribDataIsDef(per))
        s = QString::asprintf(" %3.0fs", per);
    else
        s = QString::asprintf("     ");
    r += s;

    return r;
}


//===================================================================================
//===================================================================================
BoardPanel::BoardPanel (QWidget *parent)
    : QDockWidget (parent)
{
    this->setObjectName ("BoardPanel");
    this->setAllowedAreas (Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    this->setWindowTitle (tr("Weather data"));
    lastDefinedTempAltitude = Altitude (LV_TYPE_NOT_DEFINED,0);
    
    hideEmptyRows = Util::getSetting ("boardPanelHideEmpty", true).toBool();
    updateLabelsSizes();
        // "0" to have correct widget height on construct
        lbPres.setText("0");
        lbWindDir.setText("0");
        lbWindSpeed.setText("0");
        lbWindBf.setText("0");
        lbRain.setText("0");
        lbTemp.setText("0");
        lbTempMin.setText("0");
        lbTempMax.setText("0");
        lbCloud.setText("0");
        lbCloudLayers.setText("0");
        lbHumid.setText("0");
        lbDewPoint.setText("0");
        lbWaterTemp.setText("0");
        lbIsotherm0HGT.setText("0");
        lbSnowDepth.setText("0");
        lbCAPEsfc.setText("0");
        lbCINsfc.setText("0");
        // added by david
        lbReflect.setText("0");
        lbGUSTsfc.setText("0");
        lbCurrentDir.setText("0");
        lbCurrentSpeed.setText("0");
        lbAltTitle.setText("0");
        for (QLabel &label : lbLevel)
            label.setText("0");

    createInterface ();
    updateLabelsSizes ();       // the rows of fieldRows too
    createMenuPopup ();
    // Keep the width the full panel needs, whatever rows are hidden.
    mainFrame->adjustSize();
    mainFrame->setMinimumWidth (mainFrame->width ());
    updateAvailableRows ();     // no file yet

        // Clear "0"
        lbPres.setText("");
        lbWindDir.setText("");
        lbWindSpeed.setText("");
        lbWindBf.setText("");
        lbRain.setText("");
        lbTemp.setText("");
        lbTempMin.setText("");
        lbTempMax.setText("");
        lbCloud.setText("");
        lbCloudLayers.setText("");
        lbHumid.setText("");
        lbDewPoint.setText("");
        lbWaterTemp.setText("");
        lbIsotherm0HGT.setText("");
        lbSnowDepth.setText("");
        lbCAPEsfc.setText("");
        lbCINsfc.setText("");
        // added by david
        for (const FieldRow &row : fieldRows)
            row.value->setText("");
        lbReflect.setText("");
        lbGUSTsfc.setText("");
        lbCurrentDir.setText("");
        lbCurrentSpeed.setText("");
        lbAltTitle.setText("");
        for (QLabel &label : lbLevel)
            label.setText("");
    
}
//---------------------------------------------------------------
void BoardPanel::updateFonts ()
{
    updateLabelsSizes ();
    mainFrame->setMinimumWidth (0);
    mainFrameLay->activate ();
    mainFrame->adjustSize ();
    mainFrame->setMinimumWidth (mainFrame->width ());
}
//---------------------------------------------------------------
void BoardPanel::updateLabelsSizes()
{
    QFontMetrics fmt(qApp->font());
    int style = QFrame::Panel | QFrame::Sunken;

    lbLon.setMinimumWidth( fmt.horizontalAdvance("X888X88X00XX-") );
    lbLon.setFrameStyle(style);
    lbLat.setMinimumWidth( fmt.horizontalAdvance("X888X88X00XX-") );
    lbLat.setFrameStyle(style);

    lbWindDir.setMinimumWidth( fmt.horizontalAdvance("888XX-.") );
    lbWindDir.setFrameStyle(style);
    lbWindBf.setMinimumWidth( fmt.horizontalAdvance("8888Bf-") );
    lbWindBf.setFrameStyle(style);
    
    lbWindSpeed.setMinimumWidth( fmt.horizontalAdvance("888XXXXXkm/h-") );
    lbWindSpeed.setFrameStyle(style);
    
    lbGUSTsfc.setFrameStyle(style);
    lbGUSTsfc.setMinimumWidth( fmt.horizontalAdvance("888XXXXXkm/h-") );
    
    lbCurrentDir.setMinimumWidth( fmt.horizontalAdvance("888XX-.") );
    lbCurrentDir.setFrameStyle(style);
    lbCurrentSpeed.setMinimumWidth( fmt.horizontalAdvance("888XXXXXX-.") );
    lbCurrentSpeed.setFrameStyle(style);

    QString strlong = "888888888888";
    lbPres.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbPres.setFrameStyle(style);
    lbRain.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbRain.setFrameStyle(style);
    lbTemp.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbTemp.setFrameStyle(style);
    lbTempMin.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbTempMin.setFrameStyle(style);
    lbTempMax.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbTempMax.setFrameStyle(style);
    lbCloud.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbCloud.setFrameStyle(style);
    lbCloudLayers.setMinimumWidth( fmt.horizontalAdvance("100 / 100 / 100 %") );
    lbCloudLayers.setFrameStyle(style);
    for (const FieldRow &row : fieldRows) {
        int width = fmt.horizontalAdvance(strlong);
        if (ForecastFields::all().at(row.index).dataType == GRB_WEATHER)
            for (int ww=0; ww<100; ww++)
                width = qMax (width, fmt.horizontalAdvance(
                                        ForecastFields::weatherText (ww) + "0"));
        row.value->setMinimumWidth (width);
        row.value->setFrameStyle(style);
    }
    lbHumid.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbHumid.setFrameStyle(style);
    lbDewPoint.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbDewPoint.setFrameStyle(style);
    lbWaterTemp.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbWaterTemp.setFrameStyle(style);
    lbIsotherm0HGT.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbIsotherm0HGT.setFrameStyle(style);
    lbSnowDepth.setFrameStyle(style);
    lbSnowDepth.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbSnowCateg.setFrameStyle(style);
    lbSnowCateg.setMinimumWidth( fmt.horizontalAdvance(strlong) );

    //added by david
    lbReflect.setFrameStyle(style);
    lbReflect.setMinimumWidth( fmt.horizontalAdvance(strlong) );

    strlong = "888888";
    lbCAPEsfc.setFrameStyle(style);
    lbCAPEsfc.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    lbCINsfc.setFrameStyle(style);
    lbCINsfc.setMinimumWidth( fmt.horizontalAdvance(strlong) );


    
    // Altitude : hPa Geopot Temp Theta-e
//    strlong = " 850 hPa ";
//	lbWindTitle.setMinimumWidth( fmt.horizontalAdvance(strlong) );
    
    QFont fontAlt = Font::getFont(FONT_AltitudeLabel);
    QFont fontAltTitle = Font::getFont(FONT_AltitudeLabelTitle);

    // Font size: 80 % of general font size
    int sz = (int)(0.8*(qApp->font().pointSize()+0.5));
    fontAlt.setPointSize (sz);
    fontAltTitle.setPointSize (sz);
    //DBG("%d %d", qApp->font().pointSize(),sz);	
    
    lbAltTitle.setFont (fontAltTitle);
    for (QLabel &label : lbLevel)
        label.setFont (fontAlt);
    
    QFontMetrics fmtAlt (fontAlt);
    QFontMetrics fmtAltTitle (fontAltTitle);
    
    strlong = " hPa  altitude   temp     θe";
    lbAltTitle.setMinimumWidth (fmtAltTitle.horizontalAdvance(strlong));
    
    strlong = "9999 99999 gpft -99.9°C 100% 99.9°C (-99.9)";
    int wmin = fmtAlt.horizontalAdvance(strlong);
    for (QLabel &label : lbLevel)
        label.setMinimumWidth (wmin);

    //---------------------------------------
    lbWaves_sig.setFont (fontAlt);
    lbWaves_max.setFont (fontAlt);
    lbWaves_swl.setFont (fontAlt);
    lbWaves_wnd.setFont (fontAlt);
    lbWaves_pri.setFont (fontAlt);
    lbWaves_sec.setFont (fontAlt);
// 	lbWaves_pek.setFont (fontAlt);
    lbWaves_wcap.setFont (fontAlt);
 }

//---------------------------------------------------------------
void BoardPanel::addWidget (QWidget *widget)
{
    mainFrameLay->addWidget (widget);
}
//=================================================================
BoardPanelCell::BoardPanelCell (QWidget *parent, QLayout *lay)
    : QFrame (parent)
{
    setFrameStyle (QFrame::Panel | QFrame::Sunken);
    BoardPanelCell::setVisible (true); // virtual in CTOR
    lay->addWidget (this);
}

//=================================================================
QHBoxLayout * BoardPanel::newQHBoxLayout () {
    int hsp = 1;	// horizontal spacing
    int vsp = 1;	// vertical spacing
    QHBoxLayout *lay = new QHBoxLayout ();
    assert (lay);
    lay->setContentsMargins (hsp,vsp,hsp,vsp);
    lay->setSpacing (4);
    return lay;
}
//---------------------------------------------------------------
QVBoxLayout * BoardPanel::newQVBoxLayout () {
    int hsp = 1;	// horizontal spacing
    int vsp = 0;	// vertical spacing
    QVBoxLayout *lay = new QVBoxLayout ();
    assert (lay);
    lay->setContentsMargins (hsp,vsp,hsp,vsp);
    lay->setSpacing (0);
    return lay;
}


//--------------------------------------------------------------
void BoardPanel::mouseReleaseEvent (QMouseEvent *e)
{
    switch (e->button()) {

        case Qt::RightButton :
            // Affiche un menu popup
            menuPopup->exec(QCursor::pos());
            break;
        case Qt::LeftButton :
        case Qt::MiddleButton :
            break;
        default :
            break;
    }
}
//=================================================================
void BoardPanel::createMenuPopup ()
{
    menuPopup = new QMenu (this);
    assert (menuPopup);
    addAction (tr("Location"), "boardPanelPosition", cellPosition);
    addAction (tr("Wind"),     "boardPanelWind", cellWind);
    addAction (tr("Wind gust"),     "boardPanelGust", cellGust);
    addAction (tr("Current"),     "boardPanelCurrent", cellCurrent);
    addAction (tr("Pressure"), "boardPanelPressure", cellPressure);
    addAction (tr("Temperature"),"boardPanelTemp", cellTemp);
    addAction (tr("Dew point"), "boardPanelDewPoint", cellDewPoint);
    addAction (tr("Sea Temp."),"boardPanelSeaTemp", cellWaterTemp);
    addAction (tr("Temperature")+" "+tr("Min")+" "+tr("Max"),"boardTempMinMax", cellTempMinMax);
    addAction (tr("Precipitation"), "boardPanelRain", cellRain);
    addAction (tr("Cloud cover"),  "boardPanelClouds", cellClouds);
    addAction (tr("Low/mid/high clouds"), "boardPanelCloudLayers", cellCloudLayers);
    addAction (tr("Relative humidity"), "boardPanelHumidity", cellHumidRel);
    addAction (tr("Isotherm 0°C"), "boardPanelIsotherm0", cellIsotherm0);
    addAction (tr("Snow (depth)"), "boardPanelSnowDepth", cellSnowDepth);
    addAction (tr("CAPE CIN"), "boardPanelCAPE", cellCAPECIN);
    // added by david
    addAction (tr("Reflectivity"), "boardPanelReflect", cellReflect);
    for (const FieldRow &row : fieldRows) {
        const ForecastField &field = ForecastFields::all().at(row.index);
        addAction (field.title(), QString("boardPanel_") + field.id, row.cell);
    }
    addAction (tr("Altitude"), "boardPanelAltitudeData", cellAltitude);
    addAction (tr("Waves"), "boardPanelWaves", cellWaves);

    menuPopup->addSeparator ();
    QAction *ac = menuPopup->addAction (tr("Hide data missing from the file"));
    ac->setCheckable (true);
    ac->setChecked (hideEmptyRows);
    connect (ac, &QAction::triggered, this, &BoardPanel::slotHideEmptyRows);
}
//-------------------------------------------------------
void BoardPanel::slotHideEmptyRows (bool b)
{
    hideEmptyRows = b;
    Util::setSetting ("boardPanelHideEmpty", b);
    updateAvailableRows ();
}
//-------------------------------------------------------
void BoardPanel::setAvailableData (const GriddedReader *reader)
{
    availableData.clear ();
    if (reader != nullptr)
        availableData = reader->getAllDataCode ();
    updateAvailableRows ();
}
//-------------------------------------------------------
void BoardPanel::updateAvailableRows ()
{
    // One of these types in the file, at any level (or at these ones).
    auto has = [this] (std::initializer_list<int> types, int levelType = -1,
                       int levelValue = -1) {
        if (! hideEmptyRows)
            return true;
        for (const DataCode &dtc : availableData)
            for (int type : types)
                if (dtc.dataType == type
                    && (levelType < 0 || dtc.levelType == levelType)
                    && (levelValue < 0 || dtc.levelValue == levelValue))
                    return true;
        return false;
    };
    const std::initializer_list<int> altitudeTypes =
            { GRB_GEOPOT_HGT, GRB_TEMP, GRB_HUMID_REL };

    cellWind->setAvailable (has ({GRB_WIND_VX, GRB_WIND_SPEED}));
    cellGust->setAvailable (has ({GRB_WIND_GUST}));
    cellCurrent->setAvailable (has ({GRB_CUR_VX, GRB_CUR_SPEED}));
    cellPressure->setAvailable (has ({GRB_PRESSURE_MSL}));
    cellTemp->setAvailable (has ({GRB_TEMP}, LV_ABOV_GND, 2)
                         || has ({GRB_TEMP}, LV_GND_SURF, 0));
    cellDewPoint->setAvailable (has ({GRB_DEWPOINT}, LV_ABOV_GND, 2)
                    // computed from the other two when not in the file
                    || (has ({GRB_TEMP}, LV_ABOV_GND, 2)
                        && has ({GRB_HUMID_REL}, LV_ABOV_GND, 2)));
    cellWaterTemp->setAvailable (has ({GRB_WTMP}));
    cellTempMinMax->setAvailable (has ({GRB_TMIN, GRB_TMAX}));
    cellRain->setAvailable (has ({GRB_PRECIP_TOT, GRB_PRECIP_RATE}));
    cellClouds->setAvailable (has ({GRB_CLOUD_TOT}, LV_ATMOS_ALL));
    cellCloudLayers->setAvailable (has ({GRB_CLOUD_TOT}, LV_CLOUD_LOW_LAYER)
                         || has ({GRB_CLOUD_TOT}, LV_CLOUD_MID_LAYER)
                         || has ({GRB_CLOUD_TOT}, LV_CLOUD_HIG_LAYER));
    for (const FieldRow &row : fieldRows) {
        const ForecastField &field = ForecastFields::all().at(row.index);
        row.cell->setAvailable (has ({field.dataType}, field.levelType, field.levelValue));
    }
    cellHumidRel->setAvailable (has ({GRB_HUMID_REL}, LV_ABOV_GND, 2));
    cellIsotherm0->setAvailable (has ({GRB_GEOPOT_HGT}, LV_ISOTHERM0));
    cellSnowDepth->setAvailable (has ({GRB_SNOW_DEPTH}));
    cellReflect->setAvailable (has ({GRB_COMP_REFL}));
    cellCAPECIN->setAvailable (has ({GRB_CAPE, GRB_CIN}));

    bool altitude = false;
    for (int i=0; i<GEOPOTsize; i++) {
        const bool b = has (altitudeTypes, LV_ISOBARIC, GEOPOThgt(i));
        lbLevel[i].setVisible (b);
        altitude = altitude || b;
    }
    cellAltitude->setAvailable (altitude);

    bool waves = false;
    auto waveRow = [&] (QLabel &label, std::initializer_list<int> types) {
        const bool b = has (types);
        label.setVisible (b);
        waves = waves || b;
    };
    waveRow (lbWaves_sig, {GRB_WAV_SIG_HT, GRB_WAV_DIR, GRB_WAV_PER});
    waveRow (lbWaves_max, {GRB_WAV_MAX_HT, GRB_WAV_MAX_DIR, GRB_WAV_MAX_PER});
    waveRow (lbWaves_swl, {GRB_WAV_SWL_HT, GRB_WAV_SWL_DIR, GRB_WAV_SWL_PER});
    waveRow (lbWaves_wnd, {GRB_WAV_WND_HT, GRB_WAV_WND_DIR, GRB_WAV_WND_PER});
    waveRow (lbWaves_pri, {GRB_WAV_PRIM_DIR, GRB_WAV_PRIM_PER});
    waveRow (lbWaves_sec, {GRB_WAV_SCDY_DIR, GRB_WAV_SCDY_PER});
    waveRow (lbWaves_wcap, {GRB_WAV_WHITCAP_PROB});
    cellWaves->setAvailable (waves);

    mainFrame->adjustSize ();
}
//-------------------------------------------------------
void BoardPanel::addAction (const QString& title, const QString& settingName, 
                                     BoardPanelCell *cell)
{
    QAction *ac = new QAction (title, menuPopup);
    assert (ac);
    ac->setCheckable  (true);
    menuPopup->addAction (ac);
    connect (ac, SIGNAL(triggered(bool)), this, SLOT(actionTriggered(bool)));
    hashActionSettingName.insert    (ac, settingName);
    hashActionBoardPanelCell.insert (ac, cell);
    bool vis = Util::getSetting (settingName, true).toBool();
    cell->setVisible (vis);
    ac->setChecked (vis);
}
//-------------------------------------------------------
void BoardPanel::actionTriggered (bool b)
{
    QAction *ac = (QAction *) sender();
    QString settingName = hashActionSettingName.value (ac);
    BoardPanelCell *cell = hashActionBoardPanelCell.value (ac);
    Util::setSetting (settingName, b);
    cell->setVisible (b);
 //DBGQS(settingName);
 mainFrame->adjustSize();
}
//=================================================================
void BoardPanel::createInterface ()
{
    QHBoxLayout *hlay;
    //--------------------------
    mainFrame = new QWidget (this);
    assert (mainFrame);
    mainFrameLay = new QVBoxLayout();
    assert (mainFrameLay);
    mainFrameLay->setSpacing (0);
    mainFrameLay->setContentsMargins (0,0,0,0);
    mainFrame->setLayout (mainFrameLay);
    
    // put the main frame in a scrollarea
//	mainFrameLay->setSizeConstraint (QLayout::SetMinimumSize);
    scrollarea = new QScrollArea ();
    scrollarea->setFrameStyle(QFrame::NoFrame);
    this->setWidget (scrollarea);
    scrollarea->setWidget (mainFrame);
    
    cellPosition = new BoardPanelCell (mainFrame, mainFrameLay);
    cellWind = new BoardPanelCell (mainFrame, mainFrameLay);
    cellGust = new BoardPanelCell (mainFrame, mainFrameLay);
    cellCurrent = new BoardPanelCell (mainFrame, mainFrameLay);
    cellPressure = new BoardPanelCell (mainFrame, mainFrameLay);
    cellTemp = new BoardPanelCell (mainFrame, mainFrameLay);
    cellDewPoint = new BoardPanelCell (mainFrame, mainFrameLay);
    cellWaterTemp = new BoardPanelCell (mainFrame, mainFrameLay);
    cellTempMinMax = new BoardPanelCell (mainFrame, mainFrameLay);
    cellRain = new BoardPanelCell (mainFrame, mainFrameLay);
    cellClouds = new BoardPanelCell (mainFrame, mainFrameLay);
    cellCloudLayers = new BoardPanelCell (mainFrame, mainFrameLay);
    cellHumidRel = new BoardPanelCell (mainFrame, mainFrameLay);
    cellIsotherm0 = new BoardPanelCell (mainFrame, mainFrameLay);
    cellSnowDepth = new BoardPanelCell (mainFrame, mainFrameLay);
    // added by david
    cellReflect = new BoardPanelCell (mainFrame, mainFrameLay);
    cellCAPECIN = new BoardPanelCell (mainFrame, mainFrameLay);
    for (size_t i=0; i<ForecastFields::all().size(); i++) {
        const ForecastField &field = ForecastFields::all().at(i);
        if (! field.isIn (ForecastField::PANEL))
            continue;
        BoardPanelCell *cell = new BoardPanelCell (mainFrame, mainFrameLay);
        QLabel *value = new QLabel ("0");
        hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(field.title()), 10, Qt::AlignRight);
        hlay->addWidget(value, 0, Qt::AlignRight);
        cell->setLayout(hlay);
        fieldRows.push_back ({(int) i, cell, value});
    }
    cellAltitude = new BoardPanelCell (mainFrame, mainFrameLay);
    cellWaves = new BoardPanelCell (mainFrame, mainFrameLay);
        
    hlay = newQHBoxLayout ();
        hlay->addStretch (100);
        hlay->addWidget (&lbLat, 0, Qt::AlignRight);
        hlay->addWidget (&lbLon, 0, Qt::AlignRight);
        cellPosition->setLayout (hlay);
        
    hlay = newQHBoxLayout ();
        hlay->addStretch (100);
        lbWindTitle.setText (tr("Wind")+"\n"+"10 m");
        hlay->addWidget(&lbWindTitle, 0, Qt::AlignRight);
        hlay->addWidget(&lbWindDir, 0, Qt::AlignRight);
        hlay->addWidget(&lbWindBf, 0, Qt::AlignRight);
        hlay->addWidget(&lbWindSpeed, 0, Qt::AlignRight);
        cellWind->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Wind gust")), 10, Qt::AlignRight);
        hlay->addWidget(&lbGUSTsfc, 0, Qt::AlignRight);
        cellGust->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Current")), 10, Qt::AlignRight);
        hlay->addWidget(&lbCurrentDir, 0, Qt::AlignRight);
        hlay->addWidget(&lbCurrentSpeed, 0, Qt::AlignRight);
        cellCurrent->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Pressure")+" (MSL)"), 10, Qt::AlignRight);
        hlay->addWidget(&lbPres, 0, Qt::AlignRight);
        cellPressure->setLayout(hlay);
        
    hlay = newQHBoxLayout ();
        lbTempTitle.setText (tr("Temperature"));
        hlay->addWidget(&lbTempTitle, 10, Qt::AlignRight);
        hlay->addWidget(&lbTemp, 0, Qt::AlignRight);
        cellTemp->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Dew point")+" (2 m)"), 10, Qt::AlignRight);
        hlay->addWidget(&lbDewPoint, 0, Qt::AlignRight);
        cellDewPoint->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Sea temp.")), 10, Qt::AlignRight);
        hlay->addWidget(&lbWaterTemp, 0, Qt::AlignRight);
        cellWaterTemp->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Min")), 0, Qt::AlignRight);
        hlay->addWidget(&lbTempMin, 0, Qt::AlignRight);
        hlay->addWidget(new QLabel(tr("Max")), 0, Qt::AlignRight);
        hlay->addWidget(&lbTempMax, 0, Qt::AlignRight);
        cellTempMinMax->setLayout(hlay);
        
    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Precipitation")), 10, Qt::AlignRight);
        hlay->addWidget(&lbRain, 0, Qt::AlignRight);
        cellRain->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Cloud cover")), 10, Qt::AlignRight);
        hlay->addWidget(&lbCloud, 0, Qt::AlignRight);
        cellClouds->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Low/mid/high clouds")), 10, Qt::AlignRight);
        hlay->addWidget(&lbCloudLayers, 0, Qt::AlignRight);
        cellCloudLayers->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Relative humidity")+" (2 m)"), 10, Qt::AlignRight);
        hlay->addWidget(&lbHumid, 0, Qt::AlignRight);
        cellHumidRel->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Isotherm 0°C")), 10, Qt::AlignRight);
        hlay->addWidget(&lbIsotherm0HGT, 0, Qt::AlignRight);
        cellIsotherm0->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Snow depth")), 10, Qt::AlignRight);
        hlay->addWidget(&lbSnowDepth, 0, Qt::AlignRight);
        cellSnowDepth->setLayout(hlay);

    // added by david
    hlay = newQHBoxLayout ();
        hlay->addWidget(new QLabel(tr("Composite Reflectivity")), 10, Qt::AlignRight);
        hlay->addWidget(&lbReflect, 0, Qt::AlignRight);
        cellReflect->setLayout(hlay);

    hlay = newQHBoxLayout ();
        hlay->addStretch (100);
        hlay->addWidget(new QLabel(tr("CAPE")), 10, Qt::AlignRight);
        hlay->addWidget(&lbCAPEsfc, 0, Qt::AlignRight);
        hlay->addWidget(new QLabel(tr("CIN")), 10, Qt::AlignRight);
        hlay->addWidget(&lbCINsfc, 0, Qt::AlignRight);
        hlay->addWidget(new QLabel(tr("J/Kg")), 10, Qt::AlignRight);
        cellCAPECIN->setLayout(hlay);

    //--------------------------
    // Altitude data
    //--------------------------
    QVBoxLayout *vlay = newQVBoxLayout ();
        vlay->addWidget (&lbAltTitle);
        for (int i=GEOPOTsize-1; i>=0; i--)
            vlay->addWidget (&lbLevel[i]);
        cellAltitude->setLayout (vlay);


    //--------------------------
    // Waves data
    //--------------------------
    vlay = newQVBoxLayout ();
        vlay->addWidget (&lbWaves_sig);
        vlay->addWidget (&lbWaves_max);
        vlay->addWidget (&lbWaves_swl);
        vlay->addWidget (&lbWaves_wnd);
        
        vlay->addWidget (&lbWaves_pri);
        vlay->addWidget (&lbWaves_sec);
// 		vlay->addWidget (&lbWaves_pek);
        
        vlay->addWidget (&lbWaves_wcap);
        vlay->setSpacing(2);
        vlay->setContentsMargins(5,5,5,5);

        cellWaves->setLayout (vlay);

    //-------------------------------------
    // End with a stretch spacer
    mainFrameLay->addStretch (100);
}





