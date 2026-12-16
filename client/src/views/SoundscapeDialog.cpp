#include "SoundscapeDialog.h"
#include "../audio/Soundscape.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

SoundscapeDialog::SoundscapeDialog(QWidget* parent) : QDialog(parent) {
  setObjectName(QStringLiteral("soundscapeDialog"));
  setWindowTitle(QStringLiteral("烘焙屋声音"));
  auto& sound = Soundscape::instance();
  auto* outer = new QVBoxLayout(this);
  auto* title = new QLabel(windowTitle(), this);
  title->setObjectName(QStringLiteral("dialogTitle"));
  outer->addWidget(title);

  std::array<QCheckBox*, Soundscape::TrackCount> tracks{};
  for (int i = 0; i < Soundscape::TrackCount; ++i) {
    const auto track = static_cast<Soundscape::Track>(i);
    auto* box = new QCheckBox(Soundscape::title(track), this);
    box->setObjectName(QStringLiteral("soundTrack%1").arg(i));
    outer->addWidget(box);
    tracks[i] = box;
    connect(box, &QCheckBox::toggled, this, [&sound, track](bool enabled) { sound.setEnabled(track, enabled); });
  }
  auto* volumeRow = new QHBoxLayout;
  auto* volumeLabel = new QLabel(QStringLiteral("音量"), this);
  auto* volume = new QSlider(Qt::Horizontal, this);
  volume->setObjectName(QStringLiteral("soundVolume"));
  volume->setAccessibleName(volumeLabel->text());
  volume->setRange(0, 100);
  auto* percent = new QLabel(this);
  volumeRow->addWidget(volumeLabel);
  volumeRow->addWidget(volume, 1);
  volumeRow->addWidget(percent);
  outer->addLayout(volumeRow);

  auto* effects = new QCheckBox(QStringLiteral("火漆和便利贴音效"), this);
  effects->setObjectName(QStringLiteral("soundEffects"));
  outer->addWidget(effects);
  auto* status = new QLabel(this);
  status->setWordWrap(true);
  status->setProperty("muted", true);
  outer->addWidget(status);
  connect(&sound, &Soundscape::playbackError, status, &QLabel::setText);
  connect(volume, &QSlider::valueChanged, &sound, &Soundscape::setVolume);
  connect(effects, &QCheckBox::toggled, &sound, &Soundscape::setEffectsEnabled);

  auto* buttons = new QHBoxLayout;
  auto* stop = new QPushButton(QStringLiteral("暂停环境音"), this);
  stop->setObjectName(QStringLiteral("stopSoundscape"));
  auto* done = new QPushButton(QStringLiteral("完成"), this);
  done->setProperty("role", "primary");
  buttons->addWidget(stop);
  buttons->addStretch();
  buttons->addWidget(done);
  outer->addLayout(buttons);
  connect(stop, &QPushButton::clicked, &sound, &Soundscape::pauseAll);
  connect(done, &QPushButton::clicked, this, &QDialog::accept);

  const auto sync = [&sound, tracks, volume, percent, effects, stop] {
    const QSignalBlocker volumeSignal(volume);
    const QSignalBlocker effectsSignal(effects);
    for (int i = 0; i < Soundscape::TrackCount; ++i) {
      const QSignalBlocker trackSignal(tracks[i]);
      tracks[i]->setChecked(sound.enabled(static_cast<Soundscape::Track>(i)));
    }
    volume->setValue(sound.volume());
    percent->setText(QStringLiteral("%1%").arg(sound.volume()));
    effects->setChecked(sound.effectsEnabled());
    stop->setEnabled(!sound.paused());
  };
  connect(&sound, &Soundscape::changed, this, sync);
  sync();
  resize(330, sizeHint().height());
}
