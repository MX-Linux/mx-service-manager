#define QT_USE_QSTRINGBUILDER
#include "cmd.h"
#ifdef APPIMAGE_BUILD
#include "helpersession.h"
#endif

#include <QCoreApplication>
#include <QDebug>
#include <QEventLoop>
#include <QFile>

#include <unistd.h>

Cmd::Cmd(QObject *parent)
    : QProcess(parent),
      elevate {QFile::exists("/usr/bin/pkexec") ? "/usr/bin/pkexec" : "/usr/bin/gksu"},
#ifdef APPIMAGE_BUILD
      helper {QCoreApplication::applicationDirPath() + QStringLiteral("/../libexec/mx-service-manager/helper")}
#else
      helper {QStringLiteral(HELPER_PATH)}
#endif
{
}

QString Cmd::getOut(const QStringList &command, bool quiet, bool waitForFinish)
{
    run(command, quiet, waitForFinish);
    return readAll();
}

QString Cmd::getOutAsRoot(const QStringList &helperArgs, bool quiet, bool waitForFinish)
{
    runAsRoot(helperArgs, quiet, waitForFinish);
#ifdef APPIMAGE_BUILD
    if (HelperSession::instance()) {
        return QString::fromUtf8(sessionOutput);
    }
#endif
    return readAll();
}

bool Cmd::run(const QStringList &command, bool quiet, bool waitForFinish)
{
    if (state() != QProcess::NotRunning) {
        qDebug() << "Process already running:" << program() << arguments();
        return false;
    }
    if (command.isEmpty() || command.first().isEmpty()) {
        return false;
    }
    if (!quiet) {
        qDebug().noquote() << command;
    }
    QEventLoop loop;
    connect(this, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), &loop, &QEventLoop::quit);
    connect(this, &QProcess::errorOccurred, &loop, [&loop](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            loop.quit();
        }
    });
    start(command.first(), command.mid(1));
    bool completed = true;
    if (state() != QProcess::NotRunning) {
        if (waitForFinish) {
            completed = waitForFinished();
        } else {
            loop.exec();
        }
    }
    emit done();
    return completed && state() == QProcess::NotRunning && error() != QProcess::FailedToStart
           && exitStatus() == QProcess::NormalExit && exitCode() == 0;
}

bool Cmd::runAsRoot(const QStringList &helperArgs, bool quiet, bool waitForFinish)
{
#ifdef APPIMAGE_BUILD
    if (auto *session = HelperSession::instance()) {
        const auto reply = session->request(helperArgs, waitForFinish);
        sessionOutput = reply.output;
        sessionErrors = reply.errors;
        sessionUnavailable = reply.code < 0;
        if (sessionUnavailable) {
            qWarning("Administrator session unavailable. Restart MX Service Manager.");
        }
        emit done();
        return reply.code == 0;
    }
#endif
    QStringList command {helper};
    if (getuid() != 0) {
#ifdef APPIMAGE_BUILD
        command = {qEnvironmentVariable("APPIMAGE"), QStringLiteral("--run-helper")};
#endif
        command.prepend(elevate);
    }
    const bool ok = run(command + helperArgs, quiet, waitForFinish);
    if (elevationUnavailable()) {
        qWarning().noquote() << "Elevation failed for" << program() << arguments()
                             << "exitCode:" << exitCode()
                             << "stderr:" << QString::fromUtf8(readAllStandardError()).trimmed();
    }
    return ok;
}

QByteArray Cmd::rootErrors()
{
#ifdef APPIMAGE_BUILD
    if (HelperSession::instance()) {
        return sessionErrors;
    }
#endif
    return readAllStandardError();
}

bool Cmd::elevationUnavailable() const
{
#ifdef APPIMAGE_BUILD
    if (HelperSession::instance()) {
        return sessionUnavailable;
    }
#endif
    return program() == elevate && state() == QProcess::NotRunning && error() != QProcess::FailedToStart
           && exitStatus() == QProcess::NormalExit
           && (exitCode() == EXIT_CODE_PERMISSION_DENIED || exitCode() == EXIT_CODE_COMMAND_NOT_FOUND);
}
