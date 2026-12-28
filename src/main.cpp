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

#include <QApplication>
#include <QHash>
#include <QLibraryInfo>
#include <QLocale>
#include <QScreen>
#include <QSurfaceFormat>
#include <QTranslator>
#include <QTime>
#include <QMessageBox>
#include <QImageWriter>

#include "MainWindow.h"
#include "MapGLCanvas.h"
#include "Settings.h"
#include "Version.h"
#include "Font.h"
#include "Util.h"
#include "DataMeteoAbstract.h"
#include "ColorScale.h"

#include "Stylesheet.h"

//-----------------------------------------------------------
// The languages of XyGrib have codes of their own (cz, gr, cn).
//-----------------------------------------------------------
static QString localeOfLanguage (const QString &lang)
{
    static const QHash<QString, QString> locales {
        {"ar", "ar"},    {"cn", "zh_CN"}, {"cz", "cs_CZ"}, {"de", "de_DE"},
        {"es", "es_ES"}, {"fi", "fi_FI"}, {"fr", "fr_FR"}, {"gr", "el_GR"},
        {"he", "he_IL"}, {"it", "it_IT"}, {"nl", "nl_NL"}, {"pl", "pl_PL"},
        {"pt", "pt_BR"}, {"ru", "ru_RU"}
    };
    return locales.value (lang, "en_US");
}
//-----------------------------------------------------------
// Proposed at the first start.
//-----------------------------------------------------------
static QString languageOfTheSystem ()
{
    const QString name = QLocale (QLocale::system ().uiLanguages ().value (0))
                            .name ().section ('_', 0, 0);
    static const QHash<QString, QString> own {{"cs", "cz"}, {"el", "gr"}, {"zh", "cn"}};
    return own.value (name, name);
}
//-----------------------------------------------------------
static void installLanguage (const QString &lang, QTranslator &xygrib, QTranslator &system)
{
    const QLocale locale (localeOfLanguage (lang));
    QLocale::setDefault (locale);
    if (locale.language () == QLocale::English)
        return;
    if (xygrib.load (Util::pathTr (lang)))
        QApplication::installTranslator (&xygrib);
    // The standard buttons of Qt. The program for Windows has them next to it.
    const QStringList dirs {QLibraryInfo::path (QLibraryInfo::TranslationsPath),
                            QCoreApplication::applicationDirPath () + "/translations"};
    for (const QString &dir : dirs) {
        if (system.load (locale, "qtbase", "_", dir) || system.load (locale, "qt", "_", dir)) {
            QApplication::installTranslator (&system);
            return;
        }
    }
}

//===========================================================
int main (int argc, char *argv[])
{
    QApplication app(argc, argv);

    bool foundAppData;

    QCoreApplication::setOrganizationName("openGribs");
    QCoreApplication::setOrganizationDomain("opengribs.org");
    QCoreApplication::setApplicationName("XyGrib");

    Util::setSetting("AppVersion", Version::getCompleteName());


#ifdef Q_OS_MACX
    if ( QSysInfo::MacintoshVersion > QSysInfo::MV_10_8 )
    {   // fix Mac OS X 10.9 (mavericks) font issue
        // https://bugreports.qt-project.org/browse/QTBUG-32789
        QFont::insertSubstitution(".Lucida Grande UI", "Lucida Grande");
    }
    // fix the "currentPath bug" in Mac OS X 10.9 (mavericks) 
    QDir::setCurrent (QDir::cleanPath(QCoreApplication::applicationDirPath()+"/../../.."));
#endif

    // Remove warning:
    // qt.network.ssl: QSslSocket: cannot resolve SSLv2_client_method
    QLoggingCategory::setFilterRules("qt.network.ssl.warning=false");

    //----------------------------------------------------------
    // Find/initialize application settings files
    //----------------------------------------------------------
    Settings::initializeSettingsDir();
    Settings::initializeGribFilesDir();

    //----------------------------------------------------------
    // Find application data files
    //----------------------------------------------------------
    foundAppData = Settings::findAppDataDir();

   //----------------------------------------------------------
    // Fonts
    //----------------------------------------------------------
    Font::loadAllFonts();

    //----------------------------------------------------------
    // Load language
    //----------------------------------------------------------
    QTranslator trXygrib;
    QTranslator trSystem;

    // A. Degwerth [Cassidian]: added new parsing of command line options
    // added new Command line option "-Ini:<key>=<value>" to make it possible to replace
    // ini-entries via the command line.
    // e.g. zygrip.exe -Ini:appLanguage=ar starts zygrib always with the arabic UI
    bool openLatestGribFile = true;
    bool shiftsWindow = false;
    //--
    // check if we have commandline arguments which should replace some INI settings
    //--
    QStringList cmdLineArgs = QApplication::arguments();
    
    foreach(QString str, cmdLineArgs)
    {
        //qDebug() << "CommandLineArg: " << str;
        if (str.startsWith("-Ini:", Qt::CaseInsensitive))
        {
            // replace all "
            str.remove("\"");
            str.remove("-Ini:", Qt::CaseInsensitive);

            QStringList kv = str.split("=");
            if (kv.size() == 2)
            {
                // put the values into the ini
                Util::setSetting(kv[0].trimmed(),kv[1].trimmed());
                //qDebug() << "Overwrite INI:" << kv[0].trimmed() << "=" << kv[1].trimmed();
            }
        }
        else if (str == "-n")
        {
            openLatestGribFile = false;
        }
        else if (str == "-sw")
        {
            shiftsWindow = true;
        }
    }

    QString lang = Util::getSetting("appLanguage", "").toString();
    if (lang == "") {
        //----------------------------------------------------------
        // first call of XyGrib : choice language
        //----------------------------------------------------------
        DialogChooseLang langChooser (nullptr, languageOfTheSystem ());
        langChooser.exec ();
        lang = langChooser.getLanguage();
        Util::setSetting("appLanguage", lang);
    }

    //-----------------------------------------------
    // Set language
    //-----------------------------------------------
    installLanguage (lang, trXygrib, trSystem);
    //-----------------------------------------------
    // Set layout orientation
    //-----------------------------------------------
    if (lang == "ar" ) {
        QApplication::setLayoutDirection (Qt::RightToLeft);
    }
    else {
        QApplication::setLayoutDirection (Qt::LeftToRight);
    }

    //====================================================
    // Open main window
    //====================================================
    Util::setApplicationProxy ();

    // The map canvas shaders are desktop GLSL (#version 330 core), and the
    // canvas is a QOpenGLWidget: Qt composites it into the window with its
    // own context. Both must use the same API. Qt's default request is an
    // unspecified 2.0/compatibility format, which Wayland answers with an
    // OpenGL ES context -- a desktop-GL widget texture is then never
    // composited and the map stays black. On X11 / Mesa a 4.x compatibility
    // context happens to work, which is why the bug looked NVIDIA-only.
    // Install the canvas format as the application default so every context
    // belongs to the same API, but only when the driver can actually provide
    // it: otherwise Qt's defaults are left alone and the map falls back to
    // the raster renderer.
    if (! qEnvironmentVariableIsSet ("QT_XYGRIB_NO_GL")
        && Util::getSetting ("mapUseOpenGL", false).toBool ()
        && mapGLContextAvailable ()) {
        QSurfaceFormat::setDefaultFormat (mapGLCanvasFormat ());
    }

    // The size of the first start: enough for the whole tool bar.
    const QSize room = QGuiApplication::primaryScreen ()->availableSize () * 0.85;
    MainWindow *win = new MainWindow (qMax (800, room.width ()), qMax (600, room.height ()));
    assert (win);
    //-----------------------------------------------------
    if (shiftsWindow) {
        QRect rsz = QGuiApplication::primaryScreen()->availableGeometry ();
        int ws = rsz.width ();
        int hs = rsz.height ();
        int x = win->x ();
        int y = win->y ();
        int w = win->width ();
        int h = win->height ();
        int d = 20;
        if (x+w+d < ws)
            x += d;
        else
            x = 0;
        if (y+h+d < hs)
            y += d;
        else
            y = 0;
        win->move (x, y);
    }
    //---------------------
    // dark skin?
    if (Util::getSetting("showDarkSkin", true).toBool()){
        app.setStyleSheet(menuStyleSheetDef);
        win->setStyleSheet(styleSheetDef);
    }
    win->show();
    //-------------------------------------------------------------------
    // Open file (command line parameter or last open)
    //-------------------------------------------------------------------
    // A. Degwerth [Cassidian] short modifications because the command line is parsed above
    if (openLatestGribFile) {
        QString filename = "";

        if (cmdLineArgs.size() > 1) {
            // find the last argument without "-"
            for(int i = 1; i < cmdLineArgs.size(); i++)
            {
                QString arg = cmdLineArgs[i];
                //qDebug() << "CommandLineArg: " << str;
                if (! arg.startsWith("-"))
                {
                    filename = arg;
                }
            }
            if(! QFile::exists(filename)) {
                filename = "";
            }
        }
        
        if (filename == "") {
            filename = Util::getSetting("gribFileName", "").toString();
        }
        if (QFile::exists(filename))
        {
            win->openMeteoDataFile (filename);
        }

    }
    //====================================================
    // TODO implement manual selection of data folder if appData not found
    if ( ! foundAppData ){
        // implement folder selection dialog via mainwindow method
    }


    // check for new versions
    win->checkUpdates();

    return QApplication::exec();
}
