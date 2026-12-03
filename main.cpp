#include "UI/MainWindow.h"
#include "UI/Theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QTimer>

#include <algorithm>

// VNA Tool - remote front panel for the Harogic PNB-60.
//
//   VNA_Tool                              start disconnected
//   VNA_Tool --sim                        start on the built-in simulator
//   VNA_Tool --connect 192.168.0.155:5973 connect at startup
//   VNA_Tool --workspace file.vnaws       load a saved layout
//   VNA_Tool --preset                     start with the four-plot preset
//   VNA_Tool --touchstone file.s2p        open a Touchstone file (offline, it
//                                         becomes the sweep the traces show)
//   VNA_Tool --sim --snapshot out.png     save a window image after a few
//                                         sweeps and exit (for scripted checks)

int main(int argc, char** argv)
{
    // Makes qDebug/qWarning lines clickable in the Visual Studio output pane.
    qSetMessagePattern(QStringLiteral("%{file}(%{line}): %{message}"));

    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("VK2XMC"));
    QCoreApplication::setApplicationName(QStringLiteral("VNA Tool"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Remote front panel for the Harogic PNB-60 VNA"));
    parser.addHelpOption();
    const QCommandLineOption simOpt(QStringLiteral("sim"), QStringLiteral("Connect to the built-in simulator."));
    const QCommandLineOption connectOpt(QStringLiteral("connect"),
        QStringLiteral("Connect to host[:port] at startup."), QStringLiteral("host:port"));
    const QCommandLineOption workspaceOpt(QStringLiteral("workspace"),
        QStringLiteral("Load a workspace file."), QStringLiteral("file"));
    const QCommandLineOption snapshotOpt(QStringLiteral("snapshot"),
        QStringLiteral("Save a window image to <file> after a few sweeps, then exit."), QStringLiteral("file"));
    const QCommandLineOption snapshotSweepsOpt(QStringLiteral("snapshot-sweeps"),
        QStringLiteral("Sweeps to wait for before --snapshot (default 4)."), QStringLiteral("n"), QStringLiteral("4"));
    const QCommandLineOption dockOpt(QStringLiteral("show-dock"),
        QStringLiteral("Bring the dock with this title to the front (e.g. Traces, \"SCPI Console\")."),
        QStringLiteral("title"));
    const QCommandLineOption presetOpt(QStringLiteral("preset"),
        QStringLiteral("Start with the four-plot display preset."));
    const QCommandLineOption touchstoneOpt(QStringLiteral("touchstone"),
        QStringLiteral("Open a Touchstone file. May be given more than once."), QStringLiteral("file"));
    const QCommandLineOption presetAfterOpt(QStringLiteral("preset-after"),
        QStringLiteral("Apply the four-plot preset after the files are open instead of before."));
    const QCommandLineOption stimulusPresetOpt(QStringLiteral("stimulus-preset"),
        QStringLiteral("Choose a Stimulus panel preset by name before connecting (e.g. \"Antenna\")."),
        QStringLiteral("name"));
    const QCommandLineOption displayPresetOpt(QStringLiteral("display-preset"),
        QStringLiteral("Start with a display preset by name (General, Filter, \"Cable / connector\", "
                       "Amplifier, Antenna)."), QStringLiteral("name"));
    parser.addOptions({simOpt, connectOpt, workspaceOpt, snapshotOpt, snapshotSweepsOpt, dockOpt, presetOpt,
                       touchstoneOpt, presetAfterOpt, stimulusPresetOpt, displayPresetOpt});
    parser.process(app);

    Theme::apply(app);
    app.setWindowIcon(QIcon(QStringLiteral(":/Resources/vna.ico")));

    MainWindow window;
    if (parser.isSet(workspaceOpt))
        window.loadWorkspaceFile(parser.value(workspaceOpt));
    if (parser.isSet(presetOpt))
        window.applyFourPlotPreset();
    if (parser.isSet(displayPresetOpt))
        window.applyDisplayPreset(parser.value(displayPresetOpt));
    for (const QString& file : parser.values(touchstoneOpt))
        window.loadTouchstoneFile(file);
    if (parser.isSet(presetAfterOpt))
        window.applyFourPlotPreset();
    if (parser.isSet(stimulusPresetOpt))
        window.chooseStimulusPreset(parser.value(stimulusPresetOpt));
    window.show();
    for (const QString& title : parser.values(dockOpt))
        QTimer::singleShot(0, &window, [&window, title] { window.raiseDock(title); });

    if (parser.isSet(snapshotOpt)) {
        const bool instrument = parser.isSet(simOpt) || parser.isSet(connectOpt);
        window.snapshotAndQuit(parser.value(snapshotOpt),
                               instrument ? std::max(1, parser.value(snapshotSweepsOpt).toInt()) : 0);
    }

    if (parser.isSet(simOpt)) {
        ScpiEndpoint ep;
        ep.simulated = true;
        ep.host = QStringLiteral("sim");
        QTimer::singleShot(0, &window, [&window, ep] { window.connectTo(ep); });
    } else if (parser.isSet(connectOpt)) {
        const QString target = parser.value(connectOpt);
        ScpiEndpoint ep;
        const qsizetype colon = target.lastIndexOf(QLatin1Char(':'));
        ep.host = colon > 0 ? target.left(colon) : target;
        if (colon > 0)
            ep.port = target.mid(colon + 1).toUShort();
        QTimer::singleShot(0, &window, [&window, ep] { window.connectTo(ep); });
    }

    return app.exec();
}
