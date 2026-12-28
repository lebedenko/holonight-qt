# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
set pagination off
set disable-randomization off
set print thread-events off
set breakpoint pending on
break Holonight::HnIconImageProvider::~HnIconImageProvider
commands
silent
printf "IMAGES %ld %ld\n", this->cache_.d->size, this->cache_cost_bytes_
disable 1
continue
end
break lifecycleCheckpoint
commands
silent
if cycle > 0
  set $assets = ('QCache<QString, Holonight::assetAt(QString const&)::CachedAsset>'*)&'Holonight::assetAt(QString const&)::cache'
  printf "ASSETS %d %ld %ld %ld\n", cycle, $assets->d.size, $assets->total, $assets->mx
end
continue
end
run
