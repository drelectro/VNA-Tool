#pragma once

#include <QWidget>

class EngEdit;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QSpinBox;
class VnaDevice;

// Stimulus and sweep settings.
//
// Every control shows the value READ BACK from the instrument. An entry the
// instrument refuses therefore snaps back to what is actually set, and the
// refusal appears in the log.
//
// While disconnected there is nothing to read, so everything is disabled
// except the preset, which can be chosen ahead and is sent on connecting.
class StimulusPanel : public QWidget
{
    Q_OBJECT

public:
    explicit StimulusPanel(VnaDevice* device, QWidget* parent = nullptr);

    // Picks a preset by its name in the combo, exactly as the operator would:
    // sent now if connected, held for the next connection if not. Returns
    // false if there is no preset of that name.
    bool choosePreset(const QString& name);

private slots:
    void refresh();

private:
    void chooseScenario(int index);
    void applyScenario(int index);

    VnaDevice* _device = nullptr;
    QFormLayout* _form = nullptr;

    QComboBox* _mode = nullptr;
    EngEdit*   _start = nullptr;
    EngEdit*   _stop = nullptr;
    EngEdit*   _center = nullptr;
    EngEdit*   _span = nullptr;
    QSpinBox*  _points = nullptr;
    EngEdit*   _ifbw = nullptr;
    QDoubleSpinBox* _power = nullptr;
    QDoubleSpinBox* _powerStart = nullptr;
    QDoubleSpinBox* _powerStop = nullptr;
    EngEdit*   _cwFreq = nullptr;
    EngEdit*   _dwell = nullptr;
    QSpinBox*  _averaging = nullptr;
    QComboBox* _scenario = nullptr;
    QLabel*    _scenarioNote = nullptr;
    QLabel*    _sweepTime = nullptr;

    // Index into the preset combo chosen while disconnected, sent once when
    // the instrument is next ready; 0 = none. The operator asked for it, so
    // it does not break the rule that connecting changes nothing unasked.
    int _pendingScenario = 0;
};
