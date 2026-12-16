#pragma once
#include <QObject>
#include <array>

class QSoundEffect;

class Soundscape final : public QObject {
  Q_OBJECT
public:
  enum Track { Fireside, Rain, Cafe, TrackCount };
  enum Cue { WaxSeal, StickyPaper };

  static Soundscape& instance();
  static QString title(Track track);
  bool enabled(Track track) const { return m_enabled[track]; }
  bool effectsEnabled() const { return m_effectsEnabled; }
  int volume() const { return m_volume; }
  bool paused() const;

  void setEnabled(Track track, bool enabled);
  void setEffectsEnabled(bool enabled);
  void setVolume(int percent);
  void pauseAll();
  void play(Cue cue);

signals:
  void changed();
  void playbackError(const QString& description);

private:
  explicit Soundscape(QObject* parent);
  QSoundEffect* makeEffect(const char* asset, int loops);
  void updatePlayback();
  void prepareCues();

  std::array<QSoundEffect*, TrackCount> m_tracks{};
  std::array<QSoundEffect*, 2> m_cues{};
  std::array<bool, TrackCount> m_enabled{};
  int m_volume;
  bool m_effectsEnabled;
  bool m_inForeground = true;
};
