#include "Soundscape.h"

#include <QGuiApplication>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QSettings>
#include <QSoundEffect>
#include <QUrl>
#include <algorithm>

namespace {
constexpr std::array trackAssets{"fireside", "window-rain", "cafe-pages"};
constexpr std::array cueAssets{"wax-seal", "sticky-paper"};
}

Soundscape& Soundscape::instance() {
  static auto* soundscape = new Soundscape(QCoreApplication::instance());
  return *soundscape;
}

QString Soundscape::title(Track track) {
  switch (track) {
    case Fireside: return QStringLiteral("壁炉柴火");
    case Rain: return QStringLiteral("窗外细雨");
    case Cafe: return QStringLiteral("咖啡馆翻书");
    default: return {};
  }
}

Soundscape::Soundscape(QObject* parent)
  : QObject(parent),
    m_volume(qBound(0, QSettings().value(QStringLiteral("soundscape/volume"), 35).toInt(), 100)),
    m_effectsEnabled(QSettings().value(QStringLiteral("soundscape/effects"), false).toBool()) {
  if (m_effectsEnabled) prepareCues();
#ifdef Q_OS_ANDROID
  m_inForeground = qGuiApp->applicationState() == Qt::ApplicationActive;
  connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
    m_inForeground = state == Qt::ApplicationActive;
    if (!m_inForeground) {
      for (auto* cue : m_cues) if (cue) cue->stop();
    }
    updatePlayback();
  });
#endif
}

QSoundEffect* Soundscape::makeEffect(const char* asset, int loops) {
  auto* effect = new QSoundEffect(this);
  effect->setLoopCount(loops);
  connect(effect, &QSoundEffect::statusChanged, this, [this, effect] {
    if (effect->status() == QSoundEffect::Error) {
      emit playbackError(QStringLiteral("声音无法播放，请检查音频输出。"));
    } else if (effect->status() == QSoundEffect::Ready) {
      updatePlayback();
    }
  });
  effect->setSource(QUrl(QStringLiteral("qrc:/audio/%1.wav").arg(QString::fromLatin1(asset))));
  return effect;
}

bool Soundscape::paused() const {
  return std::none_of(m_enabled.begin(), m_enabled.end(), [](bool enabled) { return enabled; });
}

void Soundscape::setEnabled(Track track, bool enabled) {
  if (m_enabled[track] == enabled) return;
  m_enabled[track] = enabled;
  if (enabled && !m_tracks[track]) m_tracks[track] = makeEffect(trackAssets[track], QSoundEffect::Infinite);
  updatePlayback();
  if (enabled && QMediaDevices::defaultAudioOutput().isNull()) {
    emit playbackError(QStringLiteral("当前没有可用的音频输出设备。"));
  }
  emit changed();
}

void Soundscape::prepareCues() {
  for (std::size_t i = 0; i < cueAssets.size(); ++i) {
    if (!m_cues[i]) m_cues[i] = makeEffect(cueAssets[i], 1);
  }
}

void Soundscape::setEffectsEnabled(bool enabled) {
  if (m_effectsEnabled == enabled) return;
  m_effectsEnabled = enabled;
  QSettings().setValue(QStringLiteral("soundscape/effects"), enabled);
  if (enabled) prepareCues();
  else for (auto* cue : m_cues) if (cue) cue->stop();
  updatePlayback();
  emit changed();
}

void Soundscape::setVolume(int percent) {
  percent = qBound(0, percent, 100);
  if (m_volume == percent) return;
  m_volume = percent;
  QSettings().setValue(QStringLiteral("soundscape/volume"), m_volume);
  updatePlayback();
  emit changed();
}

void Soundscape::pauseAll() {
  m_enabled.fill(false);
  updatePlayback();
  emit changed();
}

void Soundscape::play(Cue cue) {
  if (m_effectsEnabled && m_inForeground && m_volume > 0 && m_cues[cue]->isLoaded()) m_cues[cue]->play();
}

void Soundscape::updatePlayback() {
  const float gain = m_volume / 100.0f;
  for (std::size_t i = 0; i < m_tracks.size(); ++i) {
    auto* track = m_tracks[i];
    if (!track || track->status() != QSoundEffect::Ready) continue;
    track->setVolume(gain * 0.33f);
    if (m_enabled[i] && m_inForeground && m_volume > 0) {
      if (!track->isPlaying()) track->play();
    } else if (track->isPlaying()) {
      track->stop();
    }
  }
  for (auto* cue : m_cues) if (cue) cue->setVolume(gain * 0.48f);
}
