// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "iconlookuptrace.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace Holonight {
namespace {

struct LookupEvent {
  QString name;
  QSize size;
  qreal scale;
  QString outcome;
  QString theme;
  QString matched_name;
  bool cached;
};

class LookupTrace {
 public:
  explicit LookupTrace(QString path)
      : worker_{[this, path = std::move(path)] {
          QFile file{path};
          if (!file.open(QIODevice::WriteOnly | QIODevice::Append, QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
            return;
          }
          std::unique_lock lock{mutex_};
          while (!stopping_ || !pending_.empty()) {
            ready_.wait_for(lock, std::chrono::milliseconds{200},
                            [this] { return stopping_ || pending_.size() >= 128; });
            std::vector<LookupEvent> batch;
            batch.swap(pending_);
            lock.unlock();
            QByteArray lines;
            for (const auto& event : batch) {
              const QJsonObject data{
                  {QStringLiteral("name"), event.name},
                  {QStringLiteral("width"), event.size.width()},
                  {QStringLiteral("height"), event.size.height()},
                  {QStringLiteral("scale"), event.scale},
                  {QStringLiteral("outcome"), event.outcome},
                  {QStringLiteral("theme"), event.theme},
                  {QStringLiteral("matchedName"), event.matched_name},
                  {QStringLiteral("cached"), event.cached},
              };
              lines.append(QJsonDocument{data}.toJson(QJsonDocument::Compact));
              lines.append('\n');
            }
            if (!lines.isEmpty()) {
              file.write(lines);
              file.flush();
            }
            lock.lock();
          }
        }} {}

  Q_DISABLE_COPY_MOVE(LookupTrace)

  ~LookupTrace() {
    {
      const std::scoped_lock lock{mutex_};
      stopping_ = true;
    }
    ready_.notify_one();
    worker_.join();
  }

  void record(LookupEvent event) {
    const std::scoped_lock lock{mutex_};
    if (pending_.size() < 8192) {
      pending_.push_back(std::move(event));
      if (pending_.size() == 128) {
        ready_.notify_one();
      }
    }
  }

 private:
  std::mutex mutex_;
  std::condition_variable ready_;
  std::vector<LookupEvent> pending_;
  bool stopping_ = false;
  std::thread worker_;
};

}  // namespace

void traceIconLookup(const QString& source, QSize size, qreal scale, const QString& outcome, const QString& theme,
                     const QString& matched_name, bool cached) {
  static const QString destination = qEnvironmentVariable("HOLONIGHT_ICON_TRACE");
  if (destination.isEmpty()) {
    return;
  }
  static LookupTrace trace{destination};
  const bool private_source = source.contains(QLatin1Char('/')) || source.contains(QLatin1Char(':')) ||
                              source.contains(QLatin1Char('\\')) || outcome == QStringLiteral("direct");
  const bool private_theme = theme.contains(QLatin1Char('/')) || theme.contains(QLatin1Char('\\'));
  trace.record({
      .name = private_source ? QStringLiteral("<direct source>") : source,
      .size = size,
      .scale = scale,
      .outcome = outcome,
      .theme = private_theme ? QString{} : theme,
      .matched_name = private_source ? QString{} : matched_name,
      .cached = cached,
  });
}

}  // namespace Holonight
