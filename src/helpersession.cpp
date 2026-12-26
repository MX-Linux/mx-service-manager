/**********************************************************************
 *
 **********************************************************************
 * Copyright (C) 2026 MX Authors
 *
 * Authors: Adrian <adrian@mxlinux.org>
 *          MX Linux <http://mxlinux.org>
 *
 * This is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this package. If not, see <http://www.gnu.org/licenses/>.
 **********************************************************************/

#include <QDeadlineTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSemaphore>

#include "helpersession.h"

HelperSession::HelperSession(const QString &program, const QStringList &arguments)
{
    process.moveToThread(&thread);
    thread.start();
    QMetaObject::invokeMethod(&process, [this, program, arguments] {
        process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process.start(program, arguments);
    }, Qt::QueuedConnection);
    current = this;
}

HelperSession::~HelperSession()
{
    current = nullptr;
    QMetaObject::invokeMethod(&process, [this, owner = QThread::currentThread()] {
        process.closeWriteChannel();
        if (process.state() != QProcess::NotRunning) {
            process.waitForFinished(3000);
        }
        process.moveToThread(owner);
    }, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

HelperSession::Reply HelperSession::request(const QStringList &arguments, bool waitForFinish)
{
    const auto data = QJsonDocument(QJsonArray::fromStringList(arguments)).toJson(QJsonDocument::Compact) + '\n';
    if (data.size() >= 8192) {
        return {};
    }

    // Only the helper thread touches the pipes. GUI callers can keep processing events.
    Reply reply;
    if (waitForFinish) {
        QMetaObject::invokeMethod(&process, [&] { reply = exchange(data); }, Qt::BlockingQueuedConnection);
    } else {
        QEventLoop loop;
        QSemaphore finished;
        QMetaObject::invokeMethod(&process, [&] {
            reply = exchange(data);
            QMetaObject::invokeMethod(&loop, &QEventLoop::quit, Qt::QueuedConnection);
            finished.release();
        }, Qt::QueuedConnection);
        loop.exec();
        finished.acquire(); // The application may have quit the event loop early.
    }
    return reply;
}

HelperSession::Reply HelperSession::exchange(const QByteArray &request)
{
    if (!available) {
        return {};
    }
    // Never replay a command after a broken pipe or an incomplete reply.
    available = false;
    // Let polkit own the initial authentication timeout. Cancellation closes the pipe.
    QDeadlineTimer deadline(awaitingAuthentication ? -1 : 150000);
    if (process.state() == QProcess::NotRunning || process.write(request) != request.size()) {
        return {};
    }
    while (!process.canReadLine()) {
        if (!process.waitForReadyRead(deadline.remainingTime())) {
            return {};
        }
    }
    const auto fields = process.readLine().trimmed().split(' ');
    if (fields.size() != 3) {
        return {};
    }
    bool codeOk, outOk, errOk;
    const int code = fields[0].toInt(&codeOk);
    const int outSize = fields[1].toInt(&outOk);
    const int errSize = fields[2].toInt(&errOk);
    if (!codeOk || !outOk || !errOk || outSize < 0 || errSize < 0) {
        return {};
    }
    while (process.bytesAvailable() < qint64(outSize) + errSize) {
        if (!process.waitForReadyRead(deadline.remainingTime())) {
            return {};
        }
    }
    available = true;
    awaitingAuthentication = false;
    return {code, process.read(outSize), process.read(errSize)};
}
