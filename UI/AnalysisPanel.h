#pragma once

#include "Data/TraceModel.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QStackedWidget;

// Analyses of the active trace: measurements that take more than a marker and
// produce a result to read or to act on.
//
// One page per analysis, chosen with the combo at the top. An analysis is a
// pure function in Dsp/ run by TracePipeline on every sweep while it is
// switched on for the trace, so this panel only shows TraceResult and edits
// TraceConfig. Adding one means a config and a result beside CableConfig, a
// page here and an entry in the combo.
//
// The first is cable length from ripple, whose delay can be handed to the
// port extension of the port the trace measures.
class AnalysisPanel : public QWidget
{
    Q_OBJECT

public:
    explicit AnalysisPanel(TraceModel* model, QWidget* parent = nullptr);

    // Switches the cable length analysis on for the active trace and shows
    // its page. For the shortcut beside the port extension settings.
    void startCableLength();

private slots:
    void rebuild();
    void updateValues();

private:
    QWidget* buildCablePage();

    TraceModel* _model = nullptr;
    bool _refreshing = false;

    QLabel* _trace = nullptr;
    QComboBox* _function = nullptr;
    QStackedWidget* _pages = nullptr;

    QCheckBox* _cableEnabled = nullptr;
    QCheckBox* _cableBetweenMarkers = nullptr;
    QDoubleSpinBox* _cableVf = nullptr;
    QLabel* _cableResult = nullptr;
    QLabel* _cableRange = nullptr;
    QCheckBox* _cableWithLoss = nullptr;
    QPushButton* _cableApply = nullptr;
    QLabel* _cableExtension = nullptr;
};
