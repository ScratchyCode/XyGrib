/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2026 - Pietro Squilla - https://github.com/ScratchyCode/XyGrib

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


#include "TimeChart.h"

#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "PanelTools.h"
#include "Util.h"

static const int PLOT_HEIGHT = 130;
static const int GAP = 6;
static const int MARGIN = 6;

// Its own background, the same on every desktop: the colours of the lines were chosen on it
static QColor paper ()  { return Util::isDarkSkin () ? QColor ("#191919") : QColor ("#ffffff"); }
static QColor ink ()    { return Util::isDarkSkin () ? QColor ("#efefef") : QColor ("#191919"); }

//---------------------------------------------------------------------------
TimeChart::TimeChart (QWidget *parent) : QWidget (parent)
{
    setMouseTracking (true);
    setFocusPolicy (Qt::StrongFocus);
    QSizePolicy policy (QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth (true);
    setSizePolicy (policy);
}

// Blue, orange and green stay apart also for who does not tell some colours; the dashes do
// the rest.
void TimeChart::setStyleOfModel (Series &series, int model)
{
    static const struct { const char *light{}, *dark{}; QVector<qreal> dashes; } styles [] = {
        { "#257de0", "#338ced", {} },
        { "#f47230", "#e76624", { 6, 3 } },
        { "#00a888", "#00b894", { 1.5, 2 } },
        { "#6a4ce2", "#9887ef", { 8, 2.5, 1.5, 2.5 } },
    };
    const auto &style = styles [model % int (std::size (styles))];
    series.light  = QColor (style.light);
    series.dark   = QColor (style.dark);
    series.dashes = style.dashes;
}

void TimeChart::setContents (const Contents &newContents)
{
    data = newContents;
    if (cursorIndex >= int (data.times.size ()))
        cursorIndex = -1;
    setAccessibleName (data.title);
    updateGeometry ();
    update ();
}

void TimeChart::setCursor (int index)
{
    if (index < 0 || index >= int (data.times.size ()))
        index = -1;
    if (index == cursorIndex)
        return;
    cursorIndex = index;
    update ();
}

void TimeChart::moveCursor (int index)
{
    if (index < 0 || index >= int (data.times.size ()) || index == cursorIndex)
        return;
    setCursor (index);
    emit cursorMoved (index);
}

//---------------------------------------------------------------------------
int TimeChart::below () const                       // the days, and what changes
{
    return (data.change > 0 ? 2 : 1) * fontMetrics ().height () + GAP;
}
int TimeChart::heightForWidth (int width) const
{
    const int line = fontMetrics ().height ();
    return 2*MARGIN + line + layLegend (nullptr, width) + line + PLOT_HEIGHT * line / 16 + below ();
}
QSize TimeChart::sizeHint () const
{
    return { 420, heightForWidth (420) };
}
QSize TimeChart::minimumSizeHint () const
{
    return { fontMetrics ().averageCharWidth () * 40, heightForWidth (width ()) };
}

//---------------------------------------------------------------------------
static QString textOf (double value, int decimals)
{
    if (std::isnan (value))
        return QStringLiteral ("–");
    const double unit = std::pow (10, decimals);
    const double rounded = std::round (value * unit) / unit;
    QLocale locale;
    locale.setNumberOptions (QLocale::OmitGroupSeparator);
    return locale.toString (rounded == 0 ? 0 : rounded, 'f', decimals);     // (never -0.0)
}

int TimeChart::layLegend (QPainter *painter, int width) const
{
    const QFontMetrics metrics = fontMetrics ();
    const int sample = 26, line = metrics.height () + 2;
    // (as wide as the widest value, so that nothing moves with the cursor)
    int widest = 0;
    for (const Series &series : data.series)
        for (double value : series.values)
            widest = std::max (widest, metrics.horizontalAdvance (textOf (value, data.decimals)));
    int x = MARGIN, y = 0;
    for (const Series &series : data.series) {
        const int nameWidth = metrics.horizontalAdvance (series.name) + 6;
        const int entry = sample + nameWidth + widest;
        if (x > MARGIN && x + entry > width) {
            x = MARGIN;
            y += line;
        }
        if (painter) {
            const int top = MARGIN + fontMetrics ().height () + y;
            const QColor colour = Util::isDarkSkin () ? series.dark : series.light;
            QPen pen (colour.isValid () ? colour : ink (), series.isThick ? 3.5 : 2);
            if (! series.dashes.isEmpty ())
                pen.setDashPattern (series.dashes);
            pen.setCapStyle (Qt::FlatCap);
            painter->setPen (pen);
            painter->drawLine (QPointF (x, top + line/2.0), QPointF (x + sample - 6, top + line/2.0));
            painter->setPen (ink ());
            painter->drawText (QRect (x + sample, top, nameWidth, line),
                               Qt::AlignVCenter | Qt::AlignLeft, series.name);
            if (cursorIndex >= 0) {
                QFont bold = font ();
                bold.setBold (true);
                painter->setFont (bold);
                painter->drawText (QRect (x + sample + nameWidth, top, widest + 12, line),
                                   Qt::AlignVCenter | Qt::AlignLeft,
                                   textOf (series.values.at (size_t (cursorIndex)), data.decimals));
                painter->setFont (font ());
            }
        }
        x += entry + 16;
    }
    return y + line;
}

//---------------------------------------------------------------------------
// Steps of 1, 2 or 5
static double niceStep (double range, int most)
{
    const double rough = range / most;
    const double power = std::pow (10, std::floor (std::log10 (rough)));
    for (double step : { 1.0, 2.0, 5.0 })
        if (step * power >= rough * 0.999)
            return step * power;
    return 10 * power;
}

struct Scale
{
    double low, high, step;
    int decimals () const
    { return std::max (0, int (std::ceil (-std::log10 (step) - 1e-9))); }
};
static Scale scaleOf (const TimeChart::Contents &data)
{
    double low = INFINITY, high = -INFINITY;
    for (const auto &series : data.series)
        for (double value : series.values)
            if (! std::isnan (value)) {
                low = std::min (low, value);
                high = std::max (high, value);
            }
    if (low > high)
        low = high = 0;
    if (data.fromZero)
        low = std::min (0.0, low);
    // (two values almost equal do not become a mountain)
    const double least = 4 * std::pow (10, -data.decimals) * (data.fromZero ? 2 : 5);
    if (high - low < least) {
        high += data.fromZero ? least - (high - low) : (least - (high - low)) / 2;
        low = data.fromZero ? low : high - least;
    }
    Scale scale{};
    scale.step = niceStep (high - low, 4);
    scale.low  = std::floor (low / scale.step + 1e-6) * scale.step;
    scale.high = std::ceil (high / scale.step - 1e-6) * scale.step;
    return scale;
}

QRectF TimeChart::plotArea () const
{
    const QFontMetrics metrics = fontMetrics ();
    const Scale scale = scaleOf (data);
    // (at least as for four figures: the cursors of more charts are one under the other)
    int labels = metrics.horizontalAdvance ("0000");
    for (double v : { scale.low, scale.high })
        labels = std::max (labels, metrics.horizontalAdvance (textOf (v, scale.decimals ())));
    const int top = MARGIN + metrics.height () + layLegend (nullptr, width ()) + metrics.height ();
    const int left = MARGIN + labels + 6;
    return QRectF (left, top, width () - left - MARGIN - 6,
                   height () - top - below () - MARGIN);
}

double TimeChart::xOf (qint64 time, const QRectF &plot) const
{
    const qint64 first = data.times.front (), last = data.times.back ();
    return last == first ? plot.left ()
                         : plot.left () + plot.width () * double (time - first) / double (last - first);
}

int TimeChart::indexAt (double x) const
{
    if (data.times.empty ())
        return -1;
    const QRectF plot = plotArea ();
    int nearest = 0;
    for (size_t k = 1; k < data.times.size (); k++)
        if (std::fabs (xOf (data.times [k], plot) - x)
                < std::fabs (xOf (data.times [size_t (nearest)], plot) - x))
            nearest = int (k);
    return nearest;
}

//---------------------------------------------------------------------------
// The days, in the time zone of the program
void TimeChart::drawTimes (QPainter &painter, const QRectF &plot) const
{
    const QColor text = ink ();
    QColor grid = text;
    grid.setAlphaF (0.16f);
    const qint64 first = data.times.front (), last = data.times.back ();
    const qint64 zone = PanelTools::zoneOffset (first), day = 24*3600;
    std::vector<qint64> midnights;
    for (qint64 t = ((first + zone) / day) * day; t <= last + zone; t += day)
        midnights.push_back (t);
    const QFontMetrics metrics = fontMetrics ();
    const auto label = [] (qint64 local) {
        const QDateTime date = QDateTime::fromSecsSinceEpoch (local, Qt::UTC);
        return QLocale ().toString (date, "ddd d");
    };
    const double dayWidth = plot.width () * double (day) / double (std::max<qint64> (1, last - first));
    const int widest = metrics.horizontalAdvance ("mmm 00") + 8;
    const int every = std::max (1, int (std::ceil (widest / std::max (1.0, dayWidth))));
    for (size_t k = 0; k < midnights.size (); k++) {
        const double left = std::max (plot.left (), xOf (midnights [k] - zone, plot));
        const double right = std::min (plot.right (), xOf (midnights [k] + day - zone, plot));
        if (midnights [k] - zone > first && midnights [k] - zone < last) {
            painter.setPen (QPen (grid, 1));
            painter.drawLine (QPointF (left, plot.top ()), QPointF (left, plot.bottom ()));
        }
        // the name in the middle of its day, if there is room
        const QString name = label (midnights [k]);
        if (int (k) % every == 0 && (every > 1 || right - left >= metrics.horizontalAdvance (name))) {
            painter.setPen (text);
            const double middle = every > 1 ? left + widest/2.0 : (left + right) / 2;
            QRectF place (middle - widest/2.0, plot.bottom () + 3, widest, metrics.height ());
            if (place.right () <= width () + 2)
                painter.drawText (place, Qt::AlignCenter | Qt::TextDontClip, name);
        }
    }
}

void TimeChart::drawLine (QPainter &painter, const Series &series,
                          const std::vector<QPointF> &points) const
{
    const auto isJoined = [&] (size_t k) {
        return k > 0 && k < points.size () && ! std::isnan (series.values [k])
            && ! std::isnan (series.values [k-1])
            && (series.joined.empty () || series.joined [k]);
    };
    const QColor colour = Util::isDarkSkin () ? series.dark : series.light;
    QPen pen (colour.isValid () ? colour : ink (), series.isThick ? 3.5 : 2);
    pen.setJoinStyle (Qt::RoundJoin);
    pen.setCapStyle (series.dashes.isEmpty () ? Qt::RoundCap : Qt::FlatCap);
    if (! series.dashes.isEmpty ())
        pen.setDashPattern (series.dashes);
    painter.setBrush (Qt::NoBrush);
    QPainterPath path;
    for (size_t k = 0; k < points.size (); k++) {
        if (std::isnan (series.values [k]))
            continue;
        if (isJoined (k))
            path.lineTo (points [k]);
        else
            path.moveTo (points [k]);
        if (! isJoined (k) && ! isJoined (k+1)) {       // alone: a dot
            painter.setPen (Qt::NoPen);
            painter.setBrush (pen.color ());
            painter.drawEllipse (points [k], 3, 3);
            painter.setBrush (Qt::NoBrush);
        }
    }
    painter.setPen (pen);
    painter.drawPath (path);
}

//---------------------------------------------------------------------------
void TimeChart::paintEvent (QPaintEvent *)
{
    if (data.times.empty ())
        return;
    QPainter painter (this);
    painter.setRenderHint (QPainter::Antialiasing);
    painter.fillRect (rect (), paper ());
    const QColor text = ink ();
    const QFontMetrics metrics = fontMetrics ();
    QFont bold = font ();
    bold.setBold (true);
    painter.setPen (text);
    painter.setFont (bold);
    painter.drawText (QRect (MARGIN, MARGIN, width () - 2*MARGIN, metrics.height ()), Qt::AlignLeft | Qt::AlignVCenter,
                      data.unit.isEmpty () ? data.title : data.title + " (" + data.unit + ")");
    painter.setFont (font ());
    layLegend (&painter, width ());

    const QRectF plot = plotArea ();
    const Scale scale = scaleOf (data);
    const auto yOf = [&] (double value) {
        return plot.bottom () - plot.height () * (value - scale.low) / (scale.high - scale.low); };
    QColor grid = text;
    grid.setAlphaF (0.16f);
    const int steps = int (std::lround ((scale.high - scale.low) / scale.step));
    for (int k = 0; k <= steps; k++) {
        const double value = scale.low + k * scale.step, y = yOf (value);
        painter.setPen (QPen (grid, 1));
        painter.drawLine (QPointF (plot.left (), y), QPointF (plot.right (), y));
        painter.setPen (text);
        painter.drawText (QRectF (0, y - metrics.height ()/2.0, plot.left () - 6, metrics.height ()),
                          Qt::AlignRight | Qt::AlignVCenter, textOf (value, scale.decimals ()));
    }
    drawTimes (painter, plot);

    // Where the models are not the same any more
    const QRectF above (plot.left (), plot.top () - metrics.height () - 2, plot.width (),
                        metrics.height ());
    if (data.change > 0 && data.change < int (data.times.size ())) {
        const double x = (xOf (data.times [size_t (data.change)], plot)
                          + xOf (data.times [size_t (data.change - 1)], plot)) / 2;
        QColor shade = text;
        shade.setAlphaF (0.06f);
        painter.fillRect (QRectF (QPointF (x, plot.top ()), plot.bottomRight ()), shade);
        painter.setPen (QPen (text, 1, Qt::DashLine));
        painter.drawLine (QPointF (x, plot.top ()), QPointF (x, plot.bottom ()));
        painter.setPen (text);
        const int wide = metrics.horizontalAdvance (data.changeText);
        painter.drawText (QRectF (std::min (x, plot.right () - wide), plot.bottom ()
                                        + 3 + metrics.height (), wide + 2, metrics.height ()),
                          Qt::AlignLeft | Qt::AlignVCenter, data.changeText);
    }

    // The thick one is above the others
    std::vector<const Series *> order;
    for (const Series &series : data.series)
        order.push_back (&series);
    std::stable_partition (order.begin (), order.end (), [] (const Series *s) { return ! s->isThick; });
    for (const Series *series : order) {
        std::vector<QPointF> points;
        for (size_t k = 0; k < data.times.size (); k++)
            points.emplace_back (xOf (data.times [k], plot), yOf (series->values [k]));
        drawLine (painter, *series, points);
    }

    if (cursorIndex < 0)
        return;
    const qint64 time = data.times [size_t (cursorIndex)];
    const double x = xOf (time, plot);
    painter.setPen (QPen (text, 1));
    painter.drawLine (QPointF (x, plot.top ()), QPointF (x, plot.bottom ()));
    for (const Series *series : order) {
        const double value = series->values [size_t (cursorIndex)];
        if (std::isnan (value))
            continue;
        const QColor colour = Util::isDarkSkin () ? series->dark : series->light;
        painter.setPen (QPen (paper (), 2));
        painter.setBrush (colour.isValid () ? colour : text);
        painter.drawEllipse (QPointF (x, yOf (value)), 4.5, 4.5);
    }
    const QString when = PanelTools::dayAndTime (Util::applyTimeZone (time_t (time)))
                            + QString ("  (+%1 h)").arg ((time - data.start) / 3600);
    const double wide = metrics.horizontalAdvance (when) + 4;
    painter.setPen (text);
    painter.drawText (QRectF (std::clamp (x - wide/2, plot.left (), std::max (plot.left (),
                              plot.right () - wide)), above.top (), wide, above.height ()),
                      Qt::AlignCenter | Qt::TextDontClip, when);
}

//---------------------------------------------------------------------------
void TimeChart::mouseMoveEvent (QMouseEvent *event)
{
    moveCursor (indexAt (event->position ().x ()));
}
void TimeChart::mousePressEvent (QMouseEvent *event)
{
    if (event->button () != Qt::LeftButton)
        return;
    const int index = indexAt (event->position ().x ());
    moveCursor (index);
    if (index >= 0)
        emit clicked (index);
}
void TimeChart::keyPressEvent (QKeyEvent *event)
{
    const int step = event->key () == Qt::Key_Left ? -1 : event->key () == Qt::Key_Right ? 1 : 0;
    if (step == 0) {
        QWidget::keyPressEvent (event);
        return;
    }
    moveCursor (cursorIndex < 0 ? 0 : cursorIndex + step);
    emit clicked (cursorIndex);
}
