#ifndef FAKENETWORK_H
#define FAKENETWORK_H

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <cstring>
#include <map>

// Answers like a web server, without a network.
class FakeReply : public QNetworkReply
{
    public:
        // cut: the connection is lost before the end of the body
        FakeReply (const QNetworkRequest &request, int status,
                   const QByteArray &body, QObject *parent, bool cut = false,
                   const QDateTime &modified = QDateTime ())
            : QNetworkReply (parent), body (body)
        {
            if (modified.isValid ())
                setHeader (QNetworkRequest::LastModifiedHeader, modified);
            setRequest (request);
            setUrl (request.url ());
            setAttribute (QNetworkRequest::HttpStatusCodeAttribute, status);
            open (QIODevice::ReadOnly | QIODevice::Unbuffered);
            QTimer::singleShot (0, this, [this, status, cut] {
                if (status == 404) {
                    setError (ContentNotFoundError, "not found");
                    emit errorOccurred (ContentNotFoundError);
                }
                if (cut) {
                    setError (RemoteHostClosedError, "connection closed");
                    emit errorOccurred (RemoteHostClosedError);
                }
                setFinished (true);
                emit finished ();
            });
        }
        void abort () override {}
        qint64 bytesAvailable () const override
        { return body.size () - pos + QNetworkReply::bytesAvailable (); }

    protected:
        qint64 readData (char *data, qint64 maxSize) override
        {
            const qint64 n = qMin (maxSize, body.size () - pos);
            memcpy (data, body.constData () + pos, size_t (n));
            pos += n;
            return n;
        }

    private:
        QByteArray body;
        qint64 pos = 0;
};

class FakeNetwork : public QNetworkAccessManager
{
    public:
        std::map<QString, QByteArray> files;    // part of the address, contents
        QStringList asked;
        // The answers to those who ask only for the headers: part of the
        // address, and when the file was written.
        std::map<QString, QDateTime> dates;
        QStringList headersAsked;
        int statusOfMissing = 404;
        int cuts = 0;       // how many of the next files are incomplete
        QStringList silent;         // parts of the addresses whose server does not answer
        bool honoursRanges = false; // only the bytes asked, or else the whole file

    protected:
        QNetworkReply * createRequest (Operation operation,
                                       const QNetworkRequest &request,
                                       QIODevice *) override
        {
            const QString url = request.url ().toString ();
            if (operation == HeadOperation) {
                headersAsked << url;
                for (const auto &date : dates)
                    if (url.contains (date.first))
                        return new FakeReply (request, 200, "", this, false,
                                              date.second);
                return new FakeReply (request, statusOfMissing, "", this);
            }
            asked << url;
            for (const QString &part : silent)
                if (url.contains (part))
                    return new FakeReply (request, 200, "", this, true);
            for (const auto &file : files)
                if (url.contains (file.first)) {
                    if (cuts > 0) {
                        cuts --;
                        return new FakeReply (request, 200, file.second.chopped (1000),
                                              this, true);
                    }
                    const QList<QByteArray> range = request.rawHeader ("Range").mid (6).split ('-');
                    if (honoursRanges && range.size () == 2) {
                        const qint64 begin = range [0].toLongLong ();
                        return new FakeReply (request, 206, file.second.mid (begin,
                                                range [1].toLongLong () - begin + 1), this);
                    }
                    return new FakeReply (request, 200, file.second, this);
                }
            return new FakeReply (request, 404, "<html>not found</html>", this);
        }
};

#endif
