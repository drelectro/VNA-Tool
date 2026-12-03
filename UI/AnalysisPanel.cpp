#include "AnalysisPanel.h"

#include "Theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

QString eng(double v, const char* unit, int significant = 4)
{
    return Formats::engineering(v, QString::fromLatin1(unit), significant);
}

QString row(const QString& name, const QString& value)
{
    return QStringLiteral("<tr><td style='padding-right:12px'>%1</td><td><b>%2</b></td></tr>").arg(name, value);
}

} // namespace

AnalysisPanel::AnalysisPanel(TraceModel* model, QWidget* parent)
    : QWidget(parent)
    , _model(model)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);
    auto* body = new QWidget;
    scroll->setWidget(body);
    auto* col = new QVBoxLayout(body);

    auto* top = new QFormLayout;
    _trace = new QLabel;
    _function = new QComboBox;
    top->addRow(tr("Trace"), _trace);
    top->addRow(tr("Analysis"), _function);
    col->addLayout(top);

    _pages = new QStackedWidget;
    col->addWidget(_pages);
    _function->addItem(tr("Cable length from ripple"));
    _pages->addWidget(buildCablePage());
    connect(_function, &QComboBox::activated, _pages, &QStackedWidget::setCurrentIndex);

    col->addStretch(1);

    connect(_model, &TraceModel::structureChanged, this, &AnalysisPanel::rebuild);
    connect(_model, &TraceModel::resultsChanged, this, &AnalysisPanel::updateValues);
    rebuild();
}

QWidget* AnalysisPanel::buildCablePage()
{
    auto* page = new QWidget;
    auto* col = new QVBoxLayout(page);
    col->setContentsMargins(0, 0, 0, 0);

    auto* form = new QFormLayout;
    _cableEnabled = new QCheckBox(tr("Estimate every sweep"));
    _cableEnabled->setToolTip(tr("Two reflections along a cable make the magnitude ripple with frequency. "
                                 "The ripple's period gives the delay between them, which is the cable's "
                                 "length when one of them is at the calibration plane."));
    _cableBetweenMarkers = new QCheckBox(tr("Only between the first two markers"));
    _cableBetweenMarkers->setToolTip(tr("Keeps a resonance or a filter's pass-band out of the estimate"));
    _cableVf = new QDoubleSpinBox;
    _cableVf->setRange(0.1, 1.0);
    _cableVf->setDecimals(3);
    _cableVf->setSingleStep(0.01);
    _cableVf->setToolTip(tr("Turns the delay into a length. Shared with the trace's time-domain distance "
                            "axis. The delay itself, and so the port extension, does not depend on it."));
    form->addRow(_cableEnabled);
    form->addRow(_cableBetweenMarkers);
    form->addRow(tr("Velocity factor"), _cableVf);
    col->addLayout(form);

    _cableResult = new QLabel;
    _cableResult->setTextFormat(Qt::RichText);
    _cableResult->setWordWrap(true);
    _cableResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    col->addWidget(_cableResult);
    _cableRange = new QLabel;
    _cableRange->setWordWrap(true);
    _cableRange->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::Colour::kMuted.name()));
    col->addWidget(_cableRange);

    auto* box = new QGroupBox(tr("Port extension"));
    auto* ext = new QVBoxLayout(box);
    _cableWithLoss = new QCheckBox(tr("Also apply the loss"));
    _cableWithLoss->setToolTip(tr("Right only when the far end of the cable is open or shorted, so that "
                                  "everything missing from the reflection was lost in the cable"));
    _cableApply = new QPushButton;
    _cableExtension = new QLabel;
    _cableExtension->setWordWrap(true);
    ext->addWidget(_cableWithLoss);
    ext->addWidget(_cableApply);
    ext->addWidget(_cableExtension);
    col->addWidget(box);

    auto edit = [this](bool structural) {
        if (_refreshing)
            return;
        if (TraceConfig* t = _model->activeTrace()) {
            t->cable.enabled = _cableEnabled->isChecked();
            t->cable.betweenMarkers = _cableBetweenMarkers->isChecked();
            t->td.velocityFactor = _cableVf->value();
            // The trace panel shows the velocity factor too.
            if (structural)
                _model->notifyStructureChanged();
            else
                _model->changed();
        }
    };
    connect(_cableEnabled, &QCheckBox::toggled, this, [edit] { edit(false); });
    connect(_cableBetweenMarkers, &QCheckBox::toggled, this, [edit] { edit(false); });
    connect(_cableVf, &QDoubleSpinBox::valueChanged, this, [edit] { edit(true); });
    connect(_cableApply, &QPushButton::clicked, this, [this] {
        _model->applyCableToPortExtension(_model->activeIndex(), _cableWithLoss->isChecked());
    });
    return page;
}

void AnalysisPanel::startCableLength()
{
    _function->setCurrentIndex(0);
    _pages->setCurrentIndex(0);
    if (TraceConfig* t = _model->activeTrace()) {
        if (!t->cable.enabled) {
            t->cable.enabled = true;
            _model->notifyStructureChanged();
        }
    }
}

void AnalysisPanel::rebuild()
{
    _refreshing = true;
    const TraceConfig* t = _model->activeTrace();
    for (QWidget* w : {static_cast<QWidget*>(_cableEnabled), static_cast<QWidget*>(_cableBetweenMarkers),
                       static_cast<QWidget*>(_cableVf)})
        w->setEnabled(t != nullptr);
    if (t) {
        _trace->setText(QStringLiteral("<span style='color:%1'><b>%2</b></span>  %3")
                            .arg(t->color.name(), t->name(), sParamName(t->param)));
        _cableEnabled->setChecked(t->cable.enabled);
        _cableBetweenMarkers->setChecked(t->cable.betweenMarkers);
        // Not while it is being typed into.
        if (!_cableVf->hasFocus())
            _cableVf->setValue(t->td.velocityFactor);
    } else {
        _trace->setText(tr("No trace"));
    }
    _refreshing = false;
    updateValues();
}

void AnalysisPanel::updateValues()
{
    const TraceConfig* t = _model->activeTrace();
    if (!t) {
        _cableResult->setText(QString());
        _cableRange->setText(QString());
        _cableApply->setEnabled(false);
        return;
    }
    const TraceResult& r = _model->result(_model->activeIndex());
    const CableLength::Result& c = r.cable;
    const bool reflection = isReflection(t->param);
    const int port = t->param == SParam::S22 ? 1 : 0;

    // The trace panel edits the same velocity factor without a structure change.
    if (!_cableVf->hasFocus() && _cableVf->value() != t->td.velocityFactor) {
        _refreshing = true;
        _cableVf->setValue(t->td.velocityFactor);
        _refreshing = false;
    }

    if (!t->cable.enabled) {
        _cableResult->setText(QString());
    } else if (!c.valid) {
        const QString why = !c.error.isEmpty() ? c.error : !r.note.isEmpty() ? r.note : tr("No data");
        _cableResult->setText(QStringLiteral("<span style='color:%1'>%2</span>")
                                  .arg(Theme::Colour::kWarn.name(), why.toHtmlEscaped()));
    } else {
        QString text = QStringLiteral("<table>");
        text += row(tr("Length"), eng(c.length, "m"));
        text += row(tr("Delay, one way"), eng(c.delay, "s"));
        text += row(tr("Ripple period"), eng(c.ripplePeriod, "Hz"));
        text += row(tr("Ripple"), tr("%1 dB p-p, %2 in span").arg(c.rippleDb, 0, 'f', 2).arg(c.ripples, 0, 'f', 1));
        if (reflection)
            text += row(tr("Loss, one way"), tr("%1 dB if the far end is open or short").arg(c.lossDb, 0, 'f', 2));
        text += QStringLiteral("</table>");
        _cableResult->setText(text);
    }

    if (t->cable.enabled && c.maxDelay > 0.0) {
        const double perSecond = TimeDomain::kSpeedOfLight * t->td.velocityFactor;
        _cableRange->setText(tr("This span can measure %1 to %2 one way (%3 to %4).")
                                 .arg(eng(c.minDelay, "s", 3), eng(c.maxDelay, "s", 3),
                                      eng(c.minDelay * perSecond, "m", 3), eng(c.maxDelay * perSecond, "m", 3)));
    } else {
        _cableRange->setText(QString());
    }

    _cableApply->setText(reflection ? tr("Apply to port %1 extension").arg(port + 1)
                                    : tr("Apply to port extension"));
    _cableApply->setEnabled(reflection && c.valid);
    _cableWithLoss->setEnabled(reflection);
    if (reflection) {
        const PortExtension& ext = _model->workspace().ext[port];
        _cableExtension->setText(tr("Port %1 is now %2, %3 dB, %4.")
                                     .arg(port + 1)
                                     .arg(eng(ext.delay, "s"))
                                     .arg(ext.lossDb, 0, 'f', 2)
                                     .arg(ext.enabled ? tr("on") : tr("off")));
    } else {
        _cableExtension->setText(tr("A port extension is set from a reflection trace (S11 or S22)."));
    }
}
