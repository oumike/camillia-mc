// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0): Locate and the node map of
// 16_node_locate.inc, with the tile plumbing of 15_nodes_list_map.inc, on
// MeshCore's contacts. Positions are what contacts put in their adverts.
// Part of main_lvgl.cpp: the map, Locate, and the Location menu.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

// ── Tile sources ─────────────────────────────────────────────────────────────
// Tiles come from the SD cache (/camillia/map_tiles/z/x/y.png, shared with
// camillia-mt) and, when Wi-Fi is up as a station, from the tile proxy, which
// fills the cache as it goes. Plain HTTP by design; the proxy terminates TLS
// upstream.
static constexpr const char *kLiveDetailMapTileProxyBase =
    "http://maps.camillia.sumat.org";
// The SD card is shared with the rest of the UI; the tile worker never touches
// it, but cache reads and writes still take this so they cannot interleave.
static SemaphoreHandle_t s_nodesMapFsMutex = nullptr;

static bool nodesPanelCanDownloadTiles() {
    if (WiFi.status() != WL_CONNECTED) return false;
    return WiFi.getMode() != WIFI_AP;
}

class NodesMapFsGuard {
public:
    explicit NodesMapFsGuard(TickType_t waitTicks = portMAX_DELAY)
        : locked_(s_nodesMapFsMutex
                  && xSemaphoreTakeRecursive(s_nodesMapFsMutex, waitTicks) == pdTRUE) {}

    ~NodesMapFsGuard() {
        if (locked_) xSemaphoreGiveRecursive(s_nodesMapFsMutex);
    }

    bool locked() const { return locked_; }

private:
    bool locked_;
};

// Where this node thinks it is: the GPS fix when there is one, otherwise the
// last fix this session (McMesh keeps it for adverts), otherwise nothing.
static bool mapSelfPosition(double &lat, double &lon) {
    if (gpsHasFix() && (gpsLatI() != 0 || gpsLonI() != 0)) {
        lat = (double)gpsLatI() / 1e7;
        lon = (double)gpsLonI() / 1e7;
        return true;
    }
    int32_t latE6 = 0, lonE6 = 0;
    if (the_mesh.selfPosition(latE6, lonE6)) {
        lat = mapE6ToDeg(latE6);
        lon = mapE6ToDeg(lonE6);
        return true;
    }
    return false;
}

// ── Locate ───────────────────────────────────────────────────────────────────
// Contact Actions -> Locate. This is a live slippy map: Web Mercator center/zoom
// state drives visible OpenStreetMap tile requests, and each response is
// composited into one RGB565 canvas. No state/detail cache is consulted.
// Pin geometry. The head is a circle of kLocatePinW; the stem makes up the
// rest of kLocatePinH and ends at the tip.
static constexpr int kLocatePinW = 15;
static constexpr int kLocatePinH = 24;

static lv_obj_t *s_nodeLocateBackdrop = nullptr;
static lv_obj_t *s_nodeLocateModal = nullptr;

static lv_obj_t *s_nodeLocateMapBox = nullptr;
static lv_obj_t *s_nodeLocateZoomLabel = nullptr;
static lv_obj_t *s_nodeLocateTileLayer = nullptr;
static lv_obj_t *s_nodeLocateMarker = nullptr;
static int   s_locateMapW = 0;
static int   s_locateMapH = 0;
// Where the pin goes: the node being located or, on the node map, this node,
// which the node table never holds. No pin while s_locateHasPin is false.
static float s_locateNodeLat = 0.0f;
static float s_locateNodeLon = 0.0f;
static bool  s_locateHasPin = false;

static constexpr int kNodeLocateTilePx = kMapTileSizePx;
static constexpr int kNodeLocateZoomMin = kMapTileZoomMin;
static constexpr int kNodeLocateZoomDefault = kMapTileZoomRoads;
static constexpr int kNodeLocateZoomMax = kMapTileZoomMax;
// The node map's location button: this node with the mesh around it, about
// 35 km across a 320 px map at 45 degrees latitude.
static constexpr int kNodeMapSelfZoom = 10;
// Every tile the viewport can touch: as many as span it on each axis, plus one,
// since a view rarely starts on a tile edge. The map is full screen, so the
// panel sets the count, either way up -- 6 at 320x240, 9 at 480x320, 12 on the
// P4 and 15 on the CrowPanel 5". The job list fills row by row and stops here,
// so a cap below that leaves the bottom of the map unrequested.
static constexpr int nodeLocateTilesSpanned(int px) {
    return (px + kNodeLocateTilePx - 1) / kNodeLocateTilePx + 1;
}
static constexpr int kNodeLocateMaxTileJobs =
    nodeLocateTilesSpanned(DEVICE_LCD_LANDSCAPE_W / (UI_PIXEL_SCALE * UI_COORD_SCALE))
    * nodeLocateTilesSpanned(DEVICE_LCD_LANDSCAPE_H / (UI_PIXEL_SCALE * UI_COORD_SCALE));
static constexpr size_t kNodeLocateMaxTileBytes = 256U * 1024U;
static constexpr uint32_t kNodeLocatePanDebounceMs = 180UL;

struct NodeLocateTileJob {
    int zoom = kNodeLocateZoomDefault;
    int32_t tileX = 0;
    int32_t tileY = 0;
    int16_t drawX = 0;
    int16_t drawY = 0;
    uint32_t generation = 0;
    uint32_t cacheEpoch = 0;
};

static lv_obj_t *s_nodeLocateCanvas = nullptr;
static lv_draw_buf_t *s_nodeLocateCanvasBuf = nullptr;
static lv_obj_t *s_nodeLocateStatusLabel = nullptr;
static int s_nodeLocateZoom = kNodeLocateZoomDefault;
static double s_nodeLocateCenterWorldX = 0.0;
static double s_nodeLocateCenterWorldY = 0.0;
static uint32_t s_nodeLocateGeneration = 0;
static bool s_nodeLocateRefreshPending = false;
static uint32_t s_nodeLocateRefreshAtMs = 0;
static bool s_nodeLocateHasPixels = false;
static NodeLocateTileJob s_nodeLocateTileJobs[kNodeLocateMaxTileJobs];
static int s_nodeLocateTileJobCount = 0;
static int s_nodeLocateTileJobNext = 0;
static TaskHandle_t s_nodeLocateTileTask = nullptr;
static volatile bool s_nodeLocateTileBusy = false;
static volatile bool s_nodeLocateTileDone = false;
static volatile bool s_nodeLocateTileOk = false;
static NodeLocateTileJob s_nodeLocateTileRequest;
static NodeLocateTileJob s_nodeLocateTileCompleted;
static size_t s_nodeLocateTileCompletedBytes = 0;
static uint8_t *s_nodeLocateTilePng = nullptr;

// ── Contact map (Contacts -> Map) ──
// The same modal with every located contact on it instead of one pin, as a
// heat map with a dot on each.
//
// The overlay is painted into the tile canvas itself, once per pixel, whenever
// that pixel is written: after a clear, after a pan (only the strip the shift
// exposed), and after each tile lands (only that tile). The canvas is
// memmove'd on pan, so heat already painted travels with the map under it and
// never needs repainting. What makes that work is s_nodeMapHeat: a per-pixel
// intensity for the current view, rebuilt whenever the view moves. Rebuilding
// costs one small kernel stamp per node, far less than a tile decode.
static bool s_nodeLocateAllNodes = false;
struct NodeMapPoint {
    float lat;
    float lon;
};
static NodeMapPoint s_nodeMapPoints[MAX_CONTACTS];
static int s_nodeMapPointCount = 0;
// Viewport positions of the points for the view s_nodeMapHeat was built for.
static int16_t s_nodeMapScreenX[MAX_CONTACTS];
static int16_t s_nodeMapScreenY[MAX_CONTACTS];
static uint8_t *s_nodeMapHeat = nullptr;   // s_locateMapW x s_locateMapH
static int s_nodeMapHeatZoom = -1;
static double s_nodeMapHeatCenterX = 0.0;
static double s_nodeMapHeatCenterY = 0.0;

static void nodeMapRebuildOverlay();
static void nodeMapPaintRect(int x0, int y0, int x1, int y1);

static void closeNodeLocateModal() {
    lv_draw_buf_t *canvasBuf = s_nodeLocateCanvasBuf;
    s_nodeLocateGeneration++;
    s_nodeLocateRefreshPending = false;
    s_nodeLocateTileJobCount = 0;
    s_nodeLocateTileJobNext = 0;
    if (canvasBuf) lv_image_cache_drop(canvasBuf);

    if (lvObjValid(s_nodeLocateBackdrop)) {
        lv_obj_del(s_nodeLocateBackdrop);
    } else if (lvObjValid(s_nodeLocateModal)) {
        lv_obj_del(s_nodeLocateModal);
    }
    if (canvasBuf) lv_draw_buf_destroy(canvasBuf);

    s_nodeLocateBackdrop = nullptr;
    s_nodeLocateModal = nullptr;
    s_nodeLocateMapBox = nullptr;
    s_nodeLocateZoomLabel = nullptr;
    s_nodeLocateTileLayer = nullptr;
    s_nodeLocateMarker = nullptr;
    s_nodeLocateCanvas = nullptr;
    s_nodeLocateCanvasBuf = nullptr;
    s_nodeLocateStatusLabel = nullptr;
    s_nodeLocateZoom = kNodeLocateZoomDefault;
    s_nodeLocateCenterWorldX = 0.0;
    s_nodeLocateCenterWorldY = 0.0;
    s_nodeLocateHasPixels = false;
    s_locateNodeLat = 0.0f;
    s_locateNodeLon = 0.0f;
    s_locateHasPin = false;
    s_nodeLocateAllNodes = false;
    s_nodeMapPointCount = 0;
    if (s_nodeMapHeat) {
        heap_caps_free(s_nodeMapHeat);
        s_nodeMapHeat = nullptr;
    }
    s_nodeMapHeatZoom = -1;
}

// Web Mercator lives in map_math.cpp, where it is host-tested.
static double nodeLocateWorldSize(int zoom) { return mapWorldSize(zoom); }

static void nodeLocateLatLonToWorld(double lat, double lon, int zoom,
                                    double &worldX, double &worldY) {
    mapLatLonToWorld(lat, lon, zoom, worldX, worldY);
}

static void nodeLocateWorldToLatLon(double worldX, double worldY, int zoom,
                                    double &lat, double &lon) {
    mapWorldToLatLon(worldX, worldY, zoom, lat, lon);
}

static void nodeLocateNormalizeCenter() {
    const double worldSize = nodeLocateWorldSize(s_nodeLocateZoom);
    s_nodeLocateCenterWorldX = fmod(s_nodeLocateCenterWorldX, worldSize);
    if (s_nodeLocateCenterWorldX < 0.0) s_nodeLocateCenterWorldX += worldSize;

    const double halfViewport = (double)s_locateMapH * 0.5;
    const double minY = halfViewport;
    const double maxY = worldSize - halfViewport;
    if (s_nodeLocateCenterWorldY < minY) s_nodeLocateCenterWorldY = minY;
    if (s_nodeLocateCenterWorldY > maxY) s_nodeLocateCenterWorldY = maxY;
}

static void nodeLocateSetStatus(const char *text) {
    if (!s_nodeLocateStatusLabel || !lvObjValid(s_nodeLocateStatusLabel)) return;
    if (!text || !text[0]) {
        lv_obj_add_flag(s_nodeLocateStatusLabel, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_label_set_text(s_nodeLocateStatusLabel, text);
    lv_obj_clear_flag(s_nodeLocateStatusLabel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_nodeLocateStatusLabel);
}

static void nodeLocateUpdateLiveMarker() {
    if (s_nodeLocateZoomLabel && lvObjValid(s_nodeLocateZoomLabel)) {
        lv_label_set_text_fmt(s_nodeLocateZoomLabel, "%d", s_nodeLocateZoom);
    }
    if (!s_nodeLocateMarker || !lvObjValid(s_nodeLocateMarker)
        || s_locateMapW <= 0 || s_locateMapH <= 0) {
        return;
    }
    if (!s_locateHasPin) {
        lv_obj_add_flag(s_nodeLocateMarker, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    double nodeWorldX = 0.0;
    double nodeWorldY = 0.0;
    nodeLocateLatLonToWorld(s_locateNodeLat, s_locateNodeLon, s_nodeLocateZoom,
                            nodeWorldX, nodeWorldY);

    const double worldSize = nodeLocateWorldSize(s_nodeLocateZoom);
    double deltaX = nodeWorldX - s_nodeLocateCenterWorldX;
    if (deltaX > worldSize * 0.5) deltaX -= worldSize;
    if (deltaX < -worldSize * 0.5) deltaX += worldSize;
    const double deltaY = nodeWorldY - s_nodeLocateCenterWorldY;

    const int markerX = s_locateMapW / 2 + (int)lround(deltaX);
    const int markerY = s_locateMapH / 2 + (int)lround(deltaY);
    if (markerX < 0 || markerX > s_locateMapW
        || markerY < 0 || markerY > s_locateMapH) {
        lv_obj_add_flag(s_nodeLocateMarker, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    int pinX = markerX - kLocatePinW / 2;
    int pinY = markerY - kLocatePinH;
    if (pinX < 0) pinX = 0;
    if (pinY < 0) pinY = 0;
    if (pinX > s_locateMapW - kLocatePinW) pinX = s_locateMapW - kLocatePinW;
    if (pinY > s_locateMapH - kLocatePinH) pinY = s_locateMapH - kLocatePinH;
    lv_obj_set_pos(s_nodeLocateMarker, pinX, pinY);
    lv_obj_clear_flag(s_nodeLocateMarker, LV_OBJ_FLAG_HIDDEN);
}

static lv_color_t nodeLocateCanvasBgColor() {
#if !HAS_UI_THEMES
    return paperWhite();
#endif
    return (s_cfg.uiMode == UI_MODE_LIGHT) ? lv_color_hex(0xDCE6F6)
                                           : lv_color_hex(0x0A1E45);
}

static void nodeLocateClearLiveCanvas() {
    if (!s_nodeLocateCanvas || !lvObjValid(s_nodeLocateCanvas)) return;
    lv_canvas_fill_bg(s_nodeLocateCanvas, nodeLocateCanvasBgColor(), LV_OPA_COVER);
    s_nodeLocateHasPixels = false;
    if (s_nodeLocateAllNodes) {
        nodeMapRebuildOverlay();
        nodeMapPaintRect(0, 0, s_locateMapW, s_locateMapH);
        lv_draw_buf_flush_cache(s_nodeLocateCanvasBuf, nullptr);
        lv_obj_invalidate(s_nodeLocateCanvas);
    }
}

static void nodeLocateShiftLiveCanvas(int dx, int dy) {
    if (!s_nodeLocateCanvasBuf || !s_nodeLocateCanvas
        || !lvObjValid(s_nodeLocateCanvas)
        || s_locateMapW <= 0 || s_locateMapH <= 0) {
        return;
    }
    if (dx == 0 && dy == 0) return;
    if (abs(dx) >= s_locateMapW || abs(dy) >= s_locateMapH) {
        nodeLocateClearLiveCanvas();
        return;
    }

    const uint16_t fill = lv_color_to_u16(nodeLocateCanvasBgColor());
    const int yStart = (dy > 0) ? (s_locateMapH - 1) : 0;
    const int yEnd = (dy > 0) ? -1 : s_locateMapH;
    const int yStep = (dy > 0) ? -1 : 1;

    for (int destY = yStart; destY != yEnd; destY += yStep) {
        const int srcY = destY - dy;
        uint16_t *dest = (uint16_t *)(s_nodeLocateCanvasBuf->data
                                      + destY * s_nodeLocateCanvasBuf->header.stride);
        if (srcY < 0 || srcY >= s_locateMapH) {
            for (int x = 0; x < s_locateMapW; x++) dest[x] = fill;
            continue;
        }

        uint16_t *src = (uint16_t *)(s_nodeLocateCanvasBuf->data
                                     + srcY * s_nodeLocateCanvasBuf->header.stride);
        if (dx > 0) {
            memmove(dest + dx, src, (size_t)(s_locateMapW - dx) * sizeof(uint16_t));
            for (int x = 0; x < dx; x++) dest[x] = fill;
        } else if (dx < 0) {
            const int shift = -dx;
            memmove(dest, src + shift,
                    (size_t)(s_locateMapW - shift) * sizeof(uint16_t));
            for (int x = s_locateMapW - shift; x < s_locateMapW; x++) dest[x] = fill;
        } else if (dest != src) {
            memmove(dest, src, (size_t)s_locateMapW * sizeof(uint16_t));
        }
    }

    if (s_nodeLocateAllNodes) {
        // Only the newly exposed strips: everything else carried its overlay
        // along with it. The side strips stop short of the top/bottom one, so
        // a diagonal pan does not paint its corner twice.
        nodeMapRebuildOverlay();
        int keptY0 = 0;
        int keptY1 = s_locateMapH;
        if (dy > 0) { nodeMapPaintRect(0, 0, s_locateMapW, dy); keptY0 = dy; }
        if (dy < 0) {
            nodeMapPaintRect(0, s_locateMapH + dy, s_locateMapW, s_locateMapH);
            keptY1 = s_locateMapH + dy;
        }
        if (dx > 0) nodeMapPaintRect(0, keptY0, dx, keptY1);
        if (dx < 0) nodeMapPaintRect(s_locateMapW + dx, keptY0, s_locateMapW, keptY1);
    }

    lv_draw_buf_flush_cache(s_nodeLocateCanvasBuf, nullptr);
    lv_obj_invalidate(s_nodeLocateCanvas);
}

static void nodeLocateRequestLiveTiles(uint32_t delayMs, bool clearCanvas) {
    s_nodeLocateGeneration++;
    if (s_nodeLocateGeneration == 0) s_nodeLocateGeneration = 1;
    s_nodeLocateRefreshPending = true;
    s_nodeLocateRefreshAtMs = millis() + delayMs;
    s_nodeLocateTileJobCount = 0;
    s_nodeLocateTileJobNext = 0;
    if (clearCanvas) nodeLocateClearLiveCanvas();
    if (!s_nodeLocateHasPixels) nodeLocateSetStatus(TR("Loading map..."));
    nodeLocateUpdateLiveMarker();
}

static void nodeLocateBuildVisibleTileJobs() {
    s_nodeLocateTileJobCount = 0;
    s_nodeLocateTileJobNext = 0;
    if (s_locateMapW <= 0 || s_locateMapH <= 0) return;

    const double left = s_nodeLocateCenterWorldX - (double)s_locateMapW * 0.5;
    const double top = s_nodeLocateCenterWorldY - (double)s_locateMapH * 0.5;
    const int32_t firstTileX = (int32_t)floor(left / (double)kNodeLocateTilePx);
    const int32_t lastTileX = (int32_t)floor((left + s_locateMapW - 0.001)
                                             / (double)kNodeLocateTilePx);
    const int32_t firstTileY = (int32_t)floor(top / (double)kNodeLocateTilePx);
    const int32_t lastTileY = (int32_t)floor((top + s_locateMapH - 0.001)
                                             / (double)kNodeLocateTilePx);
    const int32_t tilesPerAxis = (int32_t)(1UL << s_nodeLocateZoom);

    for (int32_t rawY = firstTileY; rawY <= lastTileY; rawY++) {
        if (rawY < 0 || rawY >= tilesPerAxis) continue;
        for (int32_t rawX = firstTileX; rawX <= lastTileX; rawX++) {
            if (s_nodeLocateTileJobCount >= kNodeLocateMaxTileJobs) break;
            int32_t wrappedX = rawX % tilesPerAxis;
            if (wrappedX < 0) wrappedX += tilesPerAxis;

            NodeLocateTileJob &job = s_nodeLocateTileJobs[s_nodeLocateTileJobCount++];
            job.zoom = s_nodeLocateZoom;
            job.tileX = wrappedX;
            job.tileY = rawY;
            job.drawX = (int16_t)lround((double)rawX * kNodeLocateTilePx - left);
            job.drawY = (int16_t)lround((double)rawY * kNodeLocateTilePx - top);
            job.generation = s_nodeLocateGeneration;
            job.cacheEpoch = nodesMapTileCacheEpoch();
        }
    }

    for (int i = 0; i < s_nodeLocateTileJobCount - 1; i++) {
        int best = i;
        int bestDx = s_nodeLocateTileJobs[i].drawX + kNodeLocateTilePx / 2
                     - s_locateMapW / 2;
        int bestDy = s_nodeLocateTileJobs[i].drawY + kNodeLocateTilePx / 2
                     - s_locateMapH / 2;
        int bestDistance = bestDx * bestDx + bestDy * bestDy;
        for (int j = i + 1; j < s_nodeLocateTileJobCount; j++) {
            int dx = s_nodeLocateTileJobs[j].drawX + kNodeLocateTilePx / 2
                     - s_locateMapW / 2;
            int dy = s_nodeLocateTileJobs[j].drawY + kNodeLocateTilePx / 2
                     - s_locateMapH / 2;
            int distance = dx * dx + dy * dy;
            if (distance < bestDistance) {
                best = j;
                bestDistance = distance;
            }
        }
        if (best != i) {
            NodeLocateTileJob tmp = s_nodeLocateTileJobs[i];
            s_nodeLocateTileJobs[i] = s_nodeLocateTileJobs[best];
            s_nodeLocateTileJobs[best] = tmp;
        }
    }
}

static bool nodeLocateTileBufferReady() {
    if (s_nodeLocateTilePng) return true;
    s_nodeLocateTilePng = (uint8_t *)heap_caps_malloc(
        kNodeLocateMaxTileBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_nodeLocateTilePng) {
        Serial.println("[map] live tile buffer allocation failed");
        return false;
    }
    return true;
}

static bool nodeLocatePngBufferValid(size_t bytes) {
    return nodesMapTilePngValid(s_nodeLocateTilePng, bytes);
}

static bool nodeLocateLoadCachedTile(const NodeLocateTileJob &job, size_t &bytesOut) {
    bytesOut = 0;
#if !HAS_FILE_STORAGE
    LV_UNUSED(job);
    return false;
#else
    if (!nodeLocateTileBufferReady()) return false;
    String path = nodesMapTilePath(job.zoom, job.tileX, job.tileY);
    if (path.isEmpty()) return false;

    NodesMapFsGuard fsGuard;
    if (!fsGuard.locked() || !sdBegin() || !storageFs().exists(path.c_str())) return false;
    File file = storageFs().open(path.c_str(), FILE_READ);
    if (!file) return false;

    size_t bytes = (size_t)file.size();
    if (bytes < 24 || bytes > kNodeLocateMaxTileBytes) {
        file.close();
        storageFs().remove(path.c_str());
        return false;
    }
    size_t read = file.read(s_nodeLocateTilePng, bytes);
    file.close();
    if (read != bytes || !nodeLocatePngBufferValid(bytes)) {
        storageFs().remove(path.c_str());
        return false;
    }

    bytesOut = bytes;
    Serial.printf("[map] tile cache hit z=%d x=%ld y=%ld, %u bytes\n",
                  job.zoom, (long)job.tileX, (long)job.tileY, (unsigned)bytes);
    return true;
#endif
}

static bool nodeLocatePersistTile(const NodeLocateTileJob &job, size_t bytes) {
#if !HAS_FILE_STORAGE
    LV_UNUSED(job);
    LV_UNUSED(bytes);
    return false;
#else
    if (!nodeLocatePngBufferValid(bytes)
        || job.cacheEpoch != nodesMapTileCacheEpoch()) return false;
    String path = nodesMapTilePath(job.zoom, job.tileX, job.tileY);
    String tempPath = nodesMapTileLiveTempPath(job.zoom, job.tileX, job.tileY);
    if (path.isEmpty() || tempPath.isEmpty()) return false;

    NodesMapFsGuard fsGuard;
    if (!fsGuard.locked() || !sdBegin()) return false;
    if (job.cacheEpoch != nodesMapTileCacheEpoch()) return false;
    if (!nodesMapTileEnsureParentDirs(job.zoom, job.tileX)) return false;
    if (storageFs().exists(path.c_str()) && nodesMapTileFileValid(path.c_str())) return true;
    if (storageFs().exists(tempPath.c_str())) storageFs().remove(tempPath.c_str());

    File file = storageFs().open(tempPath.c_str(), FILE_WRITE);
    if (!file) return false;
    size_t written = file.write(s_nodeLocateTilePng, bytes);
    file.close();
    if (written != bytes) {
        storageFs().remove(tempPath.c_str());
        return false;
    }

    if (storageFs().exists(path.c_str())) storageFs().remove(path.c_str());
    if (!storageFs().rename(tempPath.c_str(), path.c_str())) {
        storageFs().remove(tempPath.c_str());
        return false;
    }
    Serial.printf("[map] tile cached z=%d x=%ld y=%ld, %u bytes\n",
                  job.zoom, (long)job.tileX, (long)job.tileY, (unsigned)bytes);
    return true;
#endif
}

static bool nodeLocateDownloadTile(const NodeLocateTileJob &job, size_t &bytesOut) {
    bytesOut = 0;
    if (!nodeLocateTileBufferReady() || !nodesPanelCanDownloadTiles()) return false;

    char base[96];
    strncpy(base, kLiveDetailMapTileProxyBase, sizeof(base) - 1);
    base[sizeof(base) - 1] = '\0';
    size_t baseLen = strlen(base);
    while (baseLen > 0 && base[baseLen - 1] == '/') base[--baseLen] = '\0';

    char url[192];
    snprintf(url, sizeof(url), "%s/%d/%ld/%ld.png",
             base, job.zoom, (long)job.tileX, (long)job.tileY);

    WiFiClient client;
    HTTPClient http;
    http.setReuse(false);
    http.setConnectTimeout(5000);
    http.setTimeout(12000);
    if (!http.begin(client, url)) {
        client.stop();
        return false;
    }
    char userAgent[112];
    snprintf(userAgent, sizeof(userAgent),
             "Camillia-MC/%s (+https://github.com/oumike/camillia-mc)",
             APP_VERSION);
    http.addHeader("User-Agent", userAgent);
    const char *responseHeaders[] = {"x-blocked"};
    http.collectHeaders(responseHeaders, 1);

    const int code = http.GET();
    if (code != HTTP_CODE_OK || http.hasHeader("x-blocked")) {
        Serial.printf("[map] live tile rejected HTTP=%d blocked=%s z=%d x=%ld y=%ld\n",
                      code,
                      http.hasHeader("x-blocked") ? http.header("x-blocked").c_str() : "no",
                      job.zoom, (long)job.tileX, (long)job.tileY);
        http.end();
        client.stop();
        return false;
    }

    WiFiClient *stream = http.getStreamPtr();
    int remaining = http.getSize();
    if (remaining > (int)kNodeLocateMaxTileBytes) {
        http.end();
        client.stop();
        return false;
    }

    size_t written = 0;
    uint32_t idleDeadline = millis() + 12000UL;
    bool ok = true;
    while (http.connected() && (remaining > 0 || remaining < 0)) {
        int available = stream->available();
        if (available <= 0) {
            if ((int32_t)(millis() - idleDeadline) >= 0) break;
            delay(1);
            continue;
        }

        size_t capacity = kNodeLocateMaxTileBytes - written;
        if (capacity == 0) {
            ok = false;
            break;
        }
        size_t wanted = (size_t)available;
        if (wanted > capacity) wanted = capacity;
        if (remaining > 0 && wanted > (size_t)remaining) wanted = (size_t)remaining;
        if (wanted > 4096U) wanted = 4096U;

        int read = stream->readBytes(s_nodeLocateTilePng + written, wanted);
        if (read <= 0) {
            if ((int32_t)(millis() - idleDeadline) >= 0) break;
            delay(1);
            continue;
        }
        written += (size_t)read;
        if (remaining > 0) remaining -= read;
        idleDeadline = millis() + 12000UL;
        if (remaining == 0) break;
        delay(1);
    }

    http.end();
    client.stop();
    ok = ok && written >= 24 && remaining <= 0 && nodeLocatePngBufferValid(written);
    if (ok) bytesOut = written;
    return ok;
}

static void nodeLocateTileTaskMain(void *arg) {
    LV_UNUSED(arg);
    NodeLocateTileJob job = s_nodeLocateTileRequest;
    size_t bytes = 0;
    bool ok = nodeLocateDownloadTile(job, bytes);
    s_nodeLocateTileCompleted = job;
    s_nodeLocateTileCompletedBytes = bytes;
    s_nodeLocateTileOk = ok;
    s_nodeLocateTileDone = true;
    s_nodeLocateTileBusy = false;
    s_nodeLocateTileTask = nullptr;
    vTaskDelete(nullptr);
}

static bool nodeLocateComposeTile(const NodeLocateTileJob &job, size_t pngBytes);

static void nodeLocateStartNextTile() {
    if (s_nodeLocateTileBusy || s_nodeLocateTileDone) return;
    if (s_nodeLocateTileJobNext >= s_nodeLocateTileJobCount) return;
    if (!nodeLocateTileBufferReady()) return;

    NodeLocateTileJob job = s_nodeLocateTileJobs[s_nodeLocateTileJobNext++];
    size_t cachedBytes = 0;
    if (nodeLocateLoadCachedTile(job, cachedBytes)) {
        if (job.generation == s_nodeLocateGeneration) {
            nodeLocateComposeTile(job, cachedBytes);
        }
        return;
    }
    if (!nodesPanelCanDownloadTiles()) return;

    s_nodeLocateTileRequest = job;
    s_nodeLocateTileOk = false;
    s_nodeLocateTileDone = false;
    s_nodeLocateTileBusy = true;
    BaseType_t rc = xTaskCreate(nodeLocateTileTaskMain,
                                "map_live_tile",
                                12288,
                                nullptr,
                                1,
                                &s_nodeLocateTileTask);
    if (rc != pdPASS) {
        s_nodeLocateTileCompleted = s_nodeLocateTileRequest;
        s_nodeLocateTileCompletedBytes = 0;
        s_nodeLocateTileOk = false;
        s_nodeLocateTileBusy = false;
        s_nodeLocateTileDone = true;
        s_nodeLocateTileTask = nullptr;
        Serial.println("[map] failed to create live tile task");
    }
}


#if defined(DEVICE_TDECK_PRO)
// Ordered dither for the 1 bpp panel.
//
// LVGL reduces this display's pixels to I1 with a single luminance cut at
// LV_DRAW_SW_I1_LUM_THRESHOLD (127) and no dithering at all. Every surface an
// OpenStreetMap tile is made of sits well above that line -- land 0xF2EFE9 is
// luminance 239, water 0xAAD3DF is 200, building fill 0xD9D0C9 is 211, minor
// roads are pure white -- so the whole tile crosses to white together and only
// label text and the darkest road casings survive. That is a map you cannot
// read.
//
// So do the reduction here instead, while the pixels are still RGB565: stretch
// the narrow band the tiles actually occupy across the full range, then dither
// to pure black and white. What reaches LVGL's threshold afterwards is already
// 0 or 255, so it has nothing left to throw away.
//
// Bayer rather than error diffusion: tiles land one at a time and the canvas is
// memmove'd on every pan, so diffused error would seam at tile edges and change
// pattern as the map moved. The matrix is indexed by each pixel's offset within
// its own tile, which keeps the texture locked to the map content across both.
// Tiles are 256 px, a multiple of 8, so the pattern is continuous across a
// tile boundary as well.
static constexpr uint8_t kNodeLocateBayer8[64] = {
     0, 32,  8, 40,  2, 34, 10, 42,
    48, 16, 56, 24, 50, 18, 58, 26,
    12, 44,  4, 36, 14, 46,  6, 38,
    60, 28, 52, 20, 62, 30, 54, 22,
     3, 35, 11, 43,  1, 33,  9, 41,
    51, 19, 59, 27, 49, 17, 57, 25,
    15, 47,  7, 39, 13, 45,  5, 37,
    63, 31, 55, 23, 61, 29, 53, 21,
};

// Anything darker than this becomes solid ink. Set just under the darkest fill
// worth keeping texture in (motorway, luminance 176) so road casings, rail and
// label text stay solid black while land, water and buildings each land on a
// visibly different density above it.
static constexpr int kNodeLocateInkFloor = 160;

static void nodeLocateDitherTile(const NodeLocateTileJob &job) {
    if (!s_nodeLocateCanvasBuf || s_locateMapW <= 0 || s_locateMapH <= 0) return;

    int x0 = job.drawX;
    int y0 = job.drawY;
    int x1 = job.drawX + kNodeLocateTilePx;
    int y1 = job.drawY + kNodeLocateTilePx;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > s_locateMapW) x1 = s_locateMapW;
    if (y1 > s_locateMapH) y1 = s_locateMapH;
    if (x0 >= x1 || y0 >= y1) return;

    for (int y = y0; y < y1; y++) {
        uint16_t *row = (uint16_t *)(s_nodeLocateCanvasBuf->data
                                     + y * s_nodeLocateCanvasBuf->header.stride);
        const int bayerRow = ((y - job.drawY) & 7) * 8;
        for (int x = x0; x < x1; x++) {
            const uint16_t px = row[x];
            const uint8_t r5 = (uint8_t)((px >> 11) & 0x1F);
            const uint8_t g6 = (uint8_t)((px >> 5) & 0x3F);
            const uint8_t b5 = (uint8_t)(px & 0x1F);
            const uint8_t r = (uint8_t)((r5 << 3) | (r5 >> 2));
            const uint8_t g = (uint8_t)((g6 << 2) | (g6 >> 4));
            const uint8_t b = (uint8_t)((b5 << 3) | (b5 >> 2));
            const int lum = (77 * r + 150 * g + 29 * b) >> 8;

            int level = 0;
            if (lum > kNodeLocateInkFloor) {
                level = (lum - kNodeLocateInkFloor) * 255
                        / (255 - kNodeLocateInkFloor);
            }
            // Cell n owns the band [4n, 4n+4); the +2 centres the comparison so
            // a stretched 0 is always black and a stretched 255 always white.
            const int threshold =
                kNodeLocateBayer8[bayerRow + ((x - job.drawX) & 7)] * 4 + 2;
            row[x] = (level > threshold) ? 0xFFFF : 0x0000;
        }
    }
}
#endif  // DEVICE_TDECK_PRO

static bool nodeLocateComposeTile(const NodeLocateTileJob &job, size_t pngBytes) {
    if (!s_nodeLocateCanvas || !lvObjValid(s_nodeLocateCanvas)
        || !s_nodeLocateCanvasBuf || !nodeLocatePngBufferValid(pngBytes)) {
        return false;
    }

    lv_image_dsc_t source = {};
    source.header.magic = LV_IMAGE_HEADER_MAGIC;
    source.data_size = (uint32_t)pngBytes;
    source.data = s_nodeLocateTilePng;

    lv_draw_image_dsc_t imageDsc;
    lv_draw_image_dsc_init(&imageDsc);
    imageDsc.src = &source;
    imageDsc.antialias = 0;

    lv_area_t tileArea = {
        job.drawX,
        job.drawY,
        (int32_t)job.drawX + kNodeLocateTilePx - 1,
        (int32_t)job.drawY + kNodeLocateTilePx - 1,
    };
    lv_layer_t layer;
    lv_canvas_init_layer(s_nodeLocateCanvas, &layer);
    lv_draw_image(&layer, &imageDsc, &tileArea);
    lv_canvas_finish_layer(s_nodeLocateCanvas, &layer);
#if defined(DEVICE_TDECK_PRO)
    nodeLocateDitherTile(job);
#endif
    if (s_nodeLocateAllNodes) {
        nodeMapPaintRect(job.drawX, job.drawY,
                         job.drawX + kNodeLocateTilePx, job.drawY + kNodeLocateTilePx);
    }
    lv_image_cache_drop(&source);
    lv_draw_buf_flush_cache(s_nodeLocateCanvasBuf, nullptr);

    s_nodeLocateHasPixels = true;
    nodeLocateSetStatus(nullptr);
    Serial.printf("[map] live tile draw z=%d x=%ld y=%ld at (%d,%d), %u bytes\n",
                  job.zoom, (long)job.tileX, (long)job.tileY,
                  (int)job.drawX, (int)job.drawY, (unsigned)pngBytes);
    return true;
}

static void serviceNodeLocateLiveMap(uint32_t nowMs) {
    if (s_nodeLocateTileDone) {
        NodeLocateTileJob completed = s_nodeLocateTileCompleted;
        size_t bytes = s_nodeLocateTileCompletedBytes;
        bool ok = s_nodeLocateTileOk;
        s_nodeLocateTileDone = false;

        bool current = s_nodeLocateModal && lvObjValid(s_nodeLocateModal)
                       && completed.generation == s_nodeLocateGeneration;
        if (ok) {
            nodeLocatePersistTile(completed, bytes);
            if (current) nodeLocateComposeTile(completed, bytes);
        } else if (!ok && current) {
            Serial.printf("[map] live tile fetch failed z=%d x=%ld y=%ld\n",
                          completed.zoom, (long)completed.tileX, (long)completed.tileY);
        }
    }

    if (!s_nodeLocateModal || !lvObjValid(s_nodeLocateModal)) return;
    if (s_nodeLocateTileBusy || s_nodeLocateTileDone) return;

    if (s_nodeLocateRefreshPending
        && (int32_t)(nowMs - s_nodeLocateRefreshAtMs) >= 0) {
        if (!nodeLocateTileBufferReady()) {
            s_nodeLocateRefreshPending = false;
            nodeLocateSetStatus(TR("Map memory unavailable"));
            return;
        }
        nodeLocateBuildVisibleTileJobs();
        s_nodeLocateRefreshPending = false;
    }

    if (!s_nodeLocateRefreshPending
        && s_nodeLocateTileJobNext < s_nodeLocateTileJobCount) {
        nodeLocateStartNextTile();
    } else if (!s_nodeLocateRefreshPending
               && s_nodeLocateTileJobCount > 0
               && s_nodeLocateTileJobNext >= s_nodeLocateTileJobCount
               && !s_nodeLocateHasPixels) {
        nodeLocateSetStatus(nodesPanelCanDownloadTiles()
                                ? TR("Map unavailable")
                                : TR("Waiting for Wi-Fi..."));
    }
}

static void nodeMapFitAll();

// Points the node map's pin at this node. Read afresh each time, since a GPS
// fix can arrive or move while the map is open. False with no position.
static bool nodeMapLoadSelfPin() {
    double lat = 0.0;
    double lon = 0.0;
    s_locateHasPin = mapSelfPosition(lat, lon);
    if (s_locateHasPin) {
        s_locateNodeLat = (float)lat;
        s_locateNodeLon = (float)lon;
    }
    return s_locateHasPin;
}

// The location button, and H/C. Puts the node back under the middle of the map
// box at the current zoom. On the node map, centres on this node at
// kNodeMapSelfZoom instead, or frames every node when it has no position.
static void nodeLocateCenterOnNode() {
    if (s_locateMapW <= 0 || s_locateMapH <= 0) return;
    if (s_nodeLocateAllNodes) {
        if (!nodeMapLoadSelfPin()) {
            nodeMapFitAll();
            return;
        }
        s_nodeLocateZoom = kNodeMapSelfZoom;
    }
    nodeLocateLatLonToWorld(s_locateNodeLat, s_locateNodeLon, s_nodeLocateZoom,
                            s_nodeLocateCenterWorldX, s_nodeLocateCenterWorldY);
    nodeLocateNormalizeCenter();
    nodeLocateRequestLiveTiles(0, true);
}

static void nodeLocateZoomStep(int delta) {
    if (!delta || s_locateMapW <= 0 || s_locateMapH <= 0) return;
    int nextZoom = s_nodeLocateZoom + delta;
    if (nextZoom < kNodeLocateZoomMin) nextZoom = kNodeLocateZoomMin;
    if (nextZoom > kNodeLocateZoomMax) nextZoom = kNodeLocateZoomMax;
    if (nextZoom == s_nodeLocateZoom) return;

    double centerLat = 0.0;
    double centerLon = 0.0;
    nodeLocateWorldToLatLon(s_nodeLocateCenterWorldX, s_nodeLocateCenterWorldY,
                            s_nodeLocateZoom, centerLat, centerLon);
    s_nodeLocateZoom = nextZoom;
    nodeLocateLatLonToWorld(centerLat, centerLon, s_nodeLocateZoom,
                            s_nodeLocateCenterWorldX, s_nodeLocateCenterWorldY);
    nodeLocateNormalizeCenter();
    nodeLocateRequestLiveTiles(0, true);
}

static void nodeLocatePanBy(int dx, int dy) {
    if (!dx && !dy) return;
    const double oldY = s_nodeLocateCenterWorldY;
    s_nodeLocateCenterWorldX -= (double)dx;
    s_nodeLocateCenterWorldY -= (double)dy;
    nodeLocateNormalizeCenter();

    int actualDy = (int)lround(oldY - s_nodeLocateCenterWorldY);
    nodeLocateShiftLiveCanvas(dx, actualDy);
    nodeLocateRequestLiveTiles(kNodeLocatePanDebounceMs, false);
}

// Drag to pan. lv_indev_get_vect() is the movement since the last event, which
// is exactly the increment wanted here — tracking a press origin ourselves
// would have to cope with the indev's own drag threshold and gesture handling.
static void onNodeLocateMapPressing(lv_event_t *e) {
    LV_UNUSED(e);
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t vect;
    lv_indev_get_vect(indev, &vect);
    nodeLocatePanBy((int)vect.x, (int)vect.y);
}

static void onNodeLocateZoomInPressed(lv_event_t *e) {
    LV_UNUSED(e);
    nodeLocateZoomStep(1);
}

static void onNodeLocateZoomOutPressed(lv_event_t *e) {
    LV_UNUSED(e);
    nodeLocateZoomStep(-1);
}

static void onNodeLocateCenterPressed(lv_event_t *e) {
    LV_UNUSED(e);
    nodeLocateCenterOnNode();
}

static void onNodeLocateClosePressed(lv_event_t *e) {
    LV_UNUSED(e);
    closeNodeLocateModal();
}

// Builds the modal around titleText: map box, canvas, chips, controls, and the
// pin when there is one node to show. Sets s_locateMapW/H; the caller picks the
// view and requests tiles. Returns false when nothing was built.
static bool nodeLocateBuildModal(const char *titleText, bool allNodes) {
    if (!s_rootScreen) return false;
    if (s_nodeLocateModal || s_nodeLocateBackdrop) return false;
    if (!s_nodesMapFsMutex) s_nodesMapFsMutex = xSemaphoreCreateRecursiveMutex();
    s_nodeLocateAllNodes = allNodes;

    const int scrW = lv_disp_get_hor_res(NULL);
    const int scrH = lv_disp_get_ver_res(NULL);
    // Edge to edge on every board (#116 began it on the P4). This was a card at
    // most 300 px wide, sized for 320-wide panels: wider ones kept a band of
    // backdrop either side -- on the CrowPanel 5"'s 800x480 the map was a strip
    // down the middle -- and even at 320 it spent a frame and a title row. The
    // title rides on the map as a chip instead and the canvas gets the whole
    // display, Locate and the node map both. The canvas is RGB565 from the LVGL
    // pool, which is 2 MB of PSRAM on every board that compiles maps
    // (lv_conf.h): 150 KB at 320x240, 300 KB at 480x320, 750 KB at 800x480.
    const int modalW = scrW;
#if UI_TOUCH_ONLY_PROFILE
    const int closeXSize = kHeltecCloseXSize;   // the X that is the way back
#else
    // A key is the way back (the close key or Enter; see the key handler), as
    // from every modal on a keyboard build. There is no outside left to tap.
    const int closeXSize = 0;
#endif
    // Full viewport height. The map box is the modal's only flex-grow child, so
    // every row reclaimed here lands in the canvas rather than in padding.
    //
    // This used to be capped at 224. Among the boards that compile Locate at
    // all the T-Deck Pro is the only portrait panel -- HAS_STATE_MAPS is 0 on
    // the Cardputer and on both Heltecs -- so the cap bound nothing except that
    // one board, where it left 96 px of a 320 px panel unused. Every landscape
    // panel here is already shorter than the cap was.
    const int modalH = scrH;

    const bool lightUi = (s_cfg.uiMode == UI_MODE_LIGHT);
    const lv_color_t modalBg = lightUi ? lv_color_hex(0xEAF1FB) : lv_color_hex(0x0E285B);
    const lv_color_t titleColor = lightUi ? lv_color_hex(0x16233A) : lv_color_hex(0xD9E8FF);
    const lv_color_t bodyColor = lightUi ? lv_color_hex(0x13243D) : lv_color_hex(0xE8F1FF);
    const lv_color_t chipBg = lightUi ? lv_color_hex(0xEAF1FB) : lv_color_hex(0x0E285B);
    const lv_color_t chipText = lightUi ? lv_color_hex(0x31445E) : lv_color_hex(0xD9E8FF);
    // Opaque on e-paper: text over the dithered map cannot be read.
    const lv_opa_t chipOpa = HAS_UI_THEMES ? LV_OPA_70 : LV_OPA_COVER;

    s_nodeLocateBackdrop = lv_obj_create(s_rootScreen);
    lv_obj_set_size(s_nodeLocateBackdrop, scrW, scrH);
    lv_obj_align(s_nodeLocateBackdrop, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_nodeLocateBackdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_nodeLocateBackdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_nodeLocateBackdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_nodeLocateBackdrop, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_nodeLocateBackdrop, 0, 0);
    lv_obj_set_style_pad_all(s_nodeLocateBackdrop, 0, 0);

    s_nodeLocateModal = lv_obj_create(s_nodeLocateBackdrop);
    lv_obj_set_size(s_nodeLocateModal, modalW, modalH);
    lv_obj_align(s_nodeLocateModal, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(s_nodeLocateModal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_nodeLocateModal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_nodeLocateModal, modalBg, 0);
    lv_obj_set_style_bg_opa(s_nodeLocateModal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_nodeLocateModal, 0, 0);
    lv_obj_set_style_pad_all(s_nodeLocateModal, 0, 0);
    lv_obj_set_style_pad_row(s_nodeLocateModal, 0, 0);
    lv_obj_set_style_radius(s_nodeLocateModal, 0, 0);
    lv_obj_set_flex_flow(s_nodeLocateModal, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_nodeLocateModal, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_move_foreground(s_nodeLocateBackdrop);

    // The map area. Its own container so the renderer can position the image and
    // the pin in coordinates that belong to nobody else.
    lv_obj_t *mapBox = lv_obj_create(s_nodeLocateModal);
    lv_obj_set_width(mapBox, lv_pct(100));
    lv_obj_set_flex_grow(mapBox, 1);
    lv_obj_clear_flag(mapBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(mapBox, nodeLocateCanvasBgColor(), 0);
    lv_obj_set_style_bg_opa(mapBox, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(mapBox, 0, 0);
    lv_obj_set_style_pad_all(mapBox, 0, 0);
    lv_obj_set_style_radius(mapBox, 0, 0);
    s_nodeLocateMapBox = mapBox;
    // The drag surface. The layers above it — tile layer, image, pin — are
    // decoration and must not swallow the press, or a drag begun on the map
    // itself (the usual case) would never reach this handler.
    lv_obj_add_flag(mapBox, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(mapBox, onNodeLocateMapPressing, LV_EVENT_PRESSING, nullptr);

    // No control strip under the map. Controls are overlaid on the map itself,
    // so the whole reclaimed height becomes viewport.

#if UI_TOUCH_ONLY_PROFILE
    {
        lv_obj_t *closeX = appendHeltecCloseX(s_nodeLocateModal, onNodeLocateClosePressed);
        // On the map itself, in from the corner like the chips.
        if (closeX) lv_obj_align(closeX, LV_ALIGN_TOP_RIGHT, -4, 4);
    }
#endif

    // Build one RGB565 viewport. Live PNG tiles are decoded into this canvas
    // one at a time, so decoded memory stays bounded regardless of how many
    // tile boundaries the viewport crosses.
    lv_obj_update_layout(s_nodeLocateModal);
    const int mapW = lv_obj_get_width(mapBox);
    const int mapH = lv_obj_get_height(mapBox);

    s_nodeLocateTileLayer = lv_obj_create(mapBox);
    lv_obj_remove_style_all(s_nodeLocateTileLayer);
    lv_obj_clear_flag(s_nodeLocateTileLayer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(s_nodeLocateTileLayer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(s_nodeLocateTileLayer, 0, 0);
    lv_obj_set_size(s_nodeLocateTileLayer, mapW, mapH);

    s_nodeLocateCanvasBuf = lv_draw_buf_create((uint32_t)mapW, (uint32_t)mapH,
                                               LV_COLOR_FORMAT_RGB565,
                                               LV_STRIDE_AUTO);
    if (s_nodeLocateCanvasBuf) {
        s_nodeLocateCanvas = lv_canvas_create(s_nodeLocateTileLayer);
        lv_canvas_set_draw_buf(s_nodeLocateCanvas, s_nodeLocateCanvasBuf);
#if UI_COORD_SCALE > 1
        // The buffer and the tile math are in layout pixels; stretch the canvas
        // over the box, which is in LVGL's (hal/ui_coord_shim.h).
        lv_image_set_inner_align(s_nodeLocateCanvas, LV_IMAGE_ALIGN_STRETCH);
        lv_obj_set_size(s_nodeLocateCanvas, mapW, mapH);
#endif
        lv_obj_set_pos(s_nodeLocateCanvas, 0, 0);
        lv_obj_clear_flag(s_nodeLocateCanvas, LV_OBJ_FLAG_CLICKABLE);
        lv_canvas_fill_bg(s_nodeLocateCanvas, nodeLocateCanvasBgColor(),
                          LV_OPA_COVER);
    }
    s_nodeLocateStatusLabel = lv_label_create(s_nodeLocateTileLayer);
    lv_obj_set_style_text_font(s_nodeLocateStatusLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_nodeLocateStatusLabel, bodyColor, 0);
    lv_obj_set_style_bg_color(s_nodeLocateStatusLabel, chipBg, 0);
    lv_obj_set_style_bg_opa(s_nodeLocateStatusLabel, chipOpa, 0);
    lv_obj_set_style_pad_all(s_nodeLocateStatusLabel, 3, 0);
    lv_obj_set_style_radius(s_nodeLocateStatusLabel, 3, 0);
    lv_label_set_text(s_nodeLocateStatusLabel,
                      s_nodeLocateCanvasBuf ? TR("Loading map...") : TR("Map memory unavailable"));
    lv_obj_center(s_nodeLocateStatusLabel);

    lv_obj_t *attribution = lv_label_create(s_nodeLocateTileLayer);
    lv_obj_set_style_text_font(attribution, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(attribution, chipText, 0);
    lv_obj_set_style_bg_color(attribution, chipBg, 0);
    lv_obj_set_style_bg_opa(attribution, chipOpa, 0);
    lv_obj_set_style_pad_left(attribution, 2, 0);
    lv_obj_set_style_pad_right(attribution, 2, 0);
    lv_label_set_text(attribution, TR("(c) OpenStreetMap"));
    lv_obj_align(attribution, LV_ALIGN_BOTTOM_LEFT, 2, -2);

    // The title as a chip, top left, stopping short of whatever holds the top
    // right corner: the X, or the zoom column on a keyboard build with touch
    // (narrowed to that below, once the column has its width).
    lv_obj_t *titleChip = lv_label_create(s_nodeLocateTileLayer);
    lv_obj_set_style_text_font(titleChip, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(titleChip, titleColor, 0);
    lv_obj_set_style_bg_color(titleChip, chipBg, 0);
    lv_obj_set_style_bg_opa(titleChip, chipOpa, 0);
    lv_obj_set_style_pad_all(titleChip, 3, 0);
    lv_obj_set_style_radius(titleChip, 3, 0);
    lv_label_set_long_mode(titleChip, LV_LABEL_LONG_DOT);
    lv_obj_set_width(titleChip, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(titleChip, mapW - closeXSize - 20, 0);
    setLabelTextEmojiSafe(titleChip, titleText);
    lv_obj_align(titleChip, LV_ALIGN_TOP_LEFT, 4, 4);

    // The pin: the node being located or, on the node map, this node. The node
    // map draws every other node into the canvas (nodeMapPaintRect()).
    {
        // A map pin rather than a dot: a round head over a short stem, tip down.
        // Built from two plain objects because there is no pin glyph to lean on —
        // this build already falls back LV_SYMBOL_GPS to LV_SYMBOL_DRIVE — and a
        // canvas would cost a buffer for something this simple.
        //
        // Red with a white outline on both parts. The outline is what keeps it
        // readable over dark map features; red alone disappears into a highway.
        s_nodeLocateMarker = lv_obj_create(s_nodeLocateTileLayer);
        lv_obj_remove_style_all(s_nodeLocateMarker);
        lv_obj_clear_flag(s_nodeLocateMarker, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(s_nodeLocateMarker, kLocatePinW, kLocatePinH);
        lv_obj_clear_flag(s_nodeLocateMarker, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *pinHead = lv_obj_create(s_nodeLocateMarker);
        lv_obj_remove_style_all(pinHead);
        lv_obj_clear_flag(pinHead, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(pinHead, kLocatePinW, kLocatePinW);
        lv_obj_set_pos(pinHead, 0, 0);
        lv_obj_set_style_radius(pinHead, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(pinHead, lv_color_hex(0xE04A4A), 0);
        lv_obj_set_style_bg_opa(pinHead, LV_OPA_COVER, 0);
        uiInkFill(pinHead);
        lv_obj_set_style_border_width(pinHead, 2, 0);
        lv_obj_set_style_border_color(pinHead, lv_color_hex(0xFFFFFF), 0);

        lv_obj_t *pinStem = lv_obj_create(s_nodeLocateMarker);
        lv_obj_remove_style_all(pinStem);
        lv_obj_clear_flag(pinStem, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(pinStem, 5, kLocatePinH - kLocatePinW + 2);
        // Overlapping the head by two rows hides the seam between them.
        lv_obj_set_pos(pinStem, (kLocatePinW - 5) / 2, kLocatePinW - 2);
        lv_obj_set_style_radius(pinStem, 1, 0);
        lv_obj_set_style_bg_color(pinStem, lv_color_hex(0xE04A4A), 0);
        lv_obj_set_style_bg_opa(pinStem, LV_OPA_COVER, 0);
        uiInkFill(pinStem);
        lv_obj_set_style_border_width(pinStem, 1, 0);
        lv_obj_set_style_border_color(pinStem, lv_color_hex(0xFFFFFF), 0);

        lv_obj_add_flag(s_nodeLocateMarker, LV_OBJ_FLAG_HIDDEN);
    }

    // Zoom / center controls overlaid on the map. Twice the size they started
    // at (24x18, glyphs at 10), which was smaller than the fingertip aiming at
    // them; a column of these still leaves most of the map clear.
    {
        lv_obj_t *ctlCol = lv_obj_create(mapBox);
        lv_obj_set_size(ctlCol, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_clear_flag(ctlCol, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(ctlCol, lv_color_hex(0x102D57), 0);
        lv_obj_set_style_bg_opa(ctlCol, HAS_UI_THEMES ? LV_OPA_70 : LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(ctlCol, lv_color_hex(0x3E649B), 0);
        lv_obj_set_style_border_width(ctlCol, 1, 0);
        lv_obj_set_style_radius(ctlCol, 4, 0);
        lv_obj_set_style_pad_all(ctlCol, 3, 0);
        lv_obj_set_style_pad_row(ctlCol, 4, 0);
        lv_obj_set_flex_flow(ctlCol, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(ctlCol, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        struct Local {
            static lv_obj_t *btn(lv_obj_t *parent, const char *text, lv_event_cb_t cb) {
                lv_obj_t *b = lv_btn_create(parent);
                lv_obj_set_style_pad_all(b, 0, 0);
                lv_obj_set_style_shadow_width(b, 0, 0);
                lv_obj_set_style_border_width(b, 1, 0);
                lv_obj_t *l = lv_label_create(b);
                lv_obj_set_size(b, 48, 36);
                lv_obj_set_style_radius(b, 5, 0);
                lv_obj_set_style_bg_color(b, lv_color_hex(0x16386F), 0);
                lv_obj_set_style_bg_opa(b, HAS_UI_THEMES ? LV_OPA_80 : LV_OPA_COVER, 0);
                lv_obj_set_style_border_color(b, lv_color_hex(0x335D9D), 0);
                lv_obj_set_style_text_font(l, &lv_font_montserrat_18, 0);
                lv_obj_set_style_text_color(l, lv_color_hex(0xE8F1FF), 0);
                lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
                lv_label_set_text(l, text);
                lv_obj_center(l);
                return b;
            }
        };

        Local::btn(ctlCol, LV_SYMBOL_PLUS, onNodeLocateZoomInPressed);
        s_nodeLocateZoomLabel = lv_label_create(ctlCol);
        lv_obj_set_width(s_nodeLocateZoomLabel, 48);
        lv_obj_set_style_text_font(s_nodeLocateZoomLabel, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(s_nodeLocateZoomLabel, bodyColor, 0);
        lv_obj_set_style_text_align(s_nodeLocateZoomLabel, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text_fmt(s_nodeLocateZoomLabel, "%d", kNodeLocateZoomDefault);
        Local::btn(ctlCol, LV_SYMBOL_MINUS, onNodeLocateZoomOutPressed);
        Local::btn(ctlCol, LV_SYMBOL_GPS, onNodeLocateCenterPressed);

        // Where there is a close X it holds the corner, so the column starts
        // under it. Where there is not, the column takes the corner and the
        // title chip stops short of it instead.
        lv_obj_align(ctlCol, LV_ALIGN_TOP_RIGHT, -4, closeXSize ? 4 + closeXSize + 4 : 4);
        lv_obj_move_foreground(ctlCol);
        if (!closeXSize) {
            lv_obj_update_layout(ctlCol);
            lv_obj_set_style_max_width(titleChip, mapW - lv_obj_get_width(ctlCol) - 20, 0);
        }
    }

    s_locateMapW = mapW;
    s_locateMapH = mapH;
    return true;
}

// The contact's last advertised position, with its name as the title. False,
// with nothing opened, when it has none.
static bool openNodeLocateModal(const uint8_t prefix[6]) {
    ContactInfo ci;
    if (!the_mesh.contactByPrefix(prefix, ci)) return false;
    if (!mapPosE6Valid(ci.gps_lat, ci.gps_lon)) return false;

    const float lat = (float)mapE6ToDeg(ci.gps_lat);
    const float lon = (float)mapE6ToDeg(ci.gps_lon);

    char titleBuf[56];
    snprintf(titleBuf, sizeof(titleBuf), TR("Locate: %s"), ci.name[0] ? ci.name : "?");
    if (!nodeLocateBuildModal(titleBuf, false)) return false;

    // Zoom 13 is the default. The selected node is the canonical view center,
    // so its pin starts exactly at the center of the map viewport.
    s_locateNodeLat = lat;
    s_locateNodeLon = lon;
    s_locateHasPin = true;
    s_nodeLocateZoom = kNodeLocateZoomDefault;
    nodeLocateLatLonToWorld(lat, lon, s_nodeLocateZoom,
                            s_nodeLocateCenterWorldX, s_nodeLocateCenterWorldY);
    nodeLocateNormalizeCenter();
    s_nodeLocateHasPixels = false;
    if (s_nodeLocateCanvasBuf) nodeLocateRequestLiveTiles(0, false);
    else nodeLocateUpdateLiveMarker();
    return true;
}

// ── Node map overlay ──
// Heat kernel radius in pixels. Fixed on screen rather than in metres, so a
// node reads as the same size blob at every zoom and clusters merge as the
// map zooms out -- which is what makes it a density map.
static constexpr int kNodeMapHeatR = 18;
// One node's peak intensity. Lone nodes land mid-ramp (teal-green); two
// overlapping go yellow-orange and three or more saturate to red.
static constexpr int kNodeMapHeatPeak = 110;
static uint8_t s_nodeMapKernel[(2 * kNodeMapHeatR + 1) * (2 * kNodeMapHeatR + 1)];
static bool s_nodeMapKernelReady = false;

static void nodeMapBuildKernel() {
    if (s_nodeMapKernelReady) return;
    const int side = 2 * kNodeMapHeatR + 1;
    const float r2 = (float)(kNodeMapHeatR * kNodeMapHeatR);
    for (int y = -kNodeMapHeatR; y <= kNodeMapHeatR; y++) {
        for (int x = -kNodeMapHeatR; x <= kNodeMapHeatR; x++) {
            float f = 1.0f - (float)(x * x + y * y) / r2;
            // Quartic falloff: a soft edge without a Gaussian's long tail.
            f = (f > 0.0f) ? f * f : 0.0f;
            s_nodeMapKernel[(y + kNodeMapHeatR) * side + (x + kNodeMapHeatR)] =
                (uint8_t)lroundf(f * (float)kNodeMapHeatPeak);
        }
    }
    s_nodeMapKernelReady = true;
}

// Positions the points and rebuilds the intensity buffer for the current view.
// A no-op when the view has not moved since the last build.
static void nodeMapRebuildOverlay() {
    if (!s_nodeLocateAllNodes || s_locateMapW <= 0 || s_locateMapH <= 0) return;
    if (s_nodeLocateZoom == s_nodeMapHeatZoom
        && s_nodeLocateCenterWorldX == s_nodeMapHeatCenterX
        && s_nodeLocateCenterWorldY == s_nodeMapHeatCenterY) {
        return;
    }
    s_nodeMapHeatZoom = s_nodeLocateZoom;
    s_nodeMapHeatCenterX = s_nodeLocateCenterWorldX;
    s_nodeMapHeatCenterY = s_nodeLocateCenterWorldY;

    const double worldSize = nodeLocateWorldSize(s_nodeLocateZoom);
    for (int i = 0; i < s_nodeMapPointCount; i++) {
        double wx = 0.0;
        double wy = 0.0;
        nodeLocateLatLonToWorld(s_nodeMapPoints[i].lat, s_nodeMapPoints[i].lon,
                                s_nodeLocateZoom, wx, wy);
        double dx = wx - s_nodeLocateCenterWorldX;
        if (dx > worldSize * 0.5) dx -= worldSize;
        if (dx < -worldSize * 0.5) dx += worldSize;
        const double sx = (double)s_locateMapW * 0.5 + dx;
        const double sy = (double)s_locateMapH * 0.5 + (wy - s_nodeLocateCenterWorldY);
        // Kept while any of its blob could reach the viewport.
        if (sx < -kNodeMapHeatR || sx > s_locateMapW + kNodeMapHeatR
            || sy < -kNodeMapHeatR || sy > s_locateMapH + kNodeMapHeatR) {
            s_nodeMapScreenX[i] = INT16_MIN;
            s_nodeMapScreenY[i] = INT16_MIN;
        } else {
            s_nodeMapScreenX[i] = (int16_t)lround(sx);
            s_nodeMapScreenY[i] = (int16_t)lround(sy);
        }
    }

    if (!HAS_UI_THEMES) return;   // no colours for heat on e-paper: dots only
    const size_t heatBytes = (size_t)s_locateMapW * (size_t)s_locateMapH;
    if (!s_nodeMapHeat) {
        s_nodeMapHeat = (uint8_t *)heap_caps_malloc(heatBytes,
                                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_nodeMapHeat) {
            s_nodeMapHeat = (uint8_t *)heap_caps_malloc(heatBytes, MALLOC_CAP_8BIT);
        }
        // Without it the map still shows every node as a dot, just no heat.
        if (!s_nodeMapHeat) Serial.println("[map] node heat buffer unavailable");
    }
    if (!s_nodeMapHeat) return;
    memset(s_nodeMapHeat, 0, heatBytes);
    nodeMapBuildKernel();
    const int side = 2 * kNodeMapHeatR + 1;
    for (int i = 0; i < s_nodeMapPointCount; i++) {
        if (s_nodeMapScreenX[i] == INT16_MIN) continue;
        const int cx = s_nodeMapScreenX[i];
        const int cy = s_nodeMapScreenY[i];
        const int y0 = max(0, cy - kNodeMapHeatR);
        const int y1 = min(s_locateMapH - 1, cy + kNodeMapHeatR);
        const int x0 = max(0, cx - kNodeMapHeatR);
        const int x1 = min(s_locateMapW - 1, cx + kNodeMapHeatR);
        for (int y = y0; y <= y1; y++) {
            uint8_t *row = s_nodeMapHeat + (size_t)y * s_locateMapW;
            const uint8_t *k = s_nodeMapKernel
                               + (y - cy + kNodeMapHeatR) * side + (kNodeMapHeatR - cx);
            for (int x = x0; x <= x1; x++) {
                const int v = row[x] + k[x];
                row[x] = (uint8_t)(v > 255 ? 255 : v);
            }
        }
    }
}

// Intensity to colour: blue, cyan, green, yellow, red at 0, 64, 128, 192, 255.
static void nodeMapHeatColor(uint8_t v, uint8_t &r, uint8_t &g, uint8_t &b) {
    static constexpr uint8_t kStops[5][3] = {
        { 48,  96, 255},
        {  0, 224, 255},
        { 64, 236,  72},
        {255, 224,   0},
        {255,  48,  32},
    };
    const int seg = (v >= 255) ? 3 : v / 64;
    const int t = (v >= 255) ? 64 : v - seg * 64;   // 0..64 within the segment
    r = (uint8_t)(kStops[seg][0] + (kStops[seg + 1][0] - kStops[seg][0]) * t / 64);
    g = (uint8_t)(kStops[seg][1] + (kStops[seg + 1][1] - kStops[seg][1]) * t / 64);
    b = (uint8_t)(kStops[seg][2] + (kStops[seg + 1][2] - kStops[seg][2]) * t / 64);
}

// Paints the overlay over canvas pixels [x0,x1) x [y0,y1) that have just been
// written. Each pixel must be painted exactly once after it is written, or the
// heat would build up on it.
static void nodeMapPaintRect(int x0, int y0, int x1, int y1) {
    if (!s_nodeLocateAllNodes || !s_nodeLocateCanvasBuf) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > s_locateMapW) x1 = s_locateMapW;
    if (y1 > s_locateMapH) y1 = s_locateMapH;
    if (x0 >= x1 || y0 >= y1) return;
    const uint32_t stride = s_nodeLocateCanvasBuf->header.stride;

    if (s_nodeMapHeat) {
        for (int y = y0; y < y1; y++) {
            uint16_t *px = (uint16_t *)(s_nodeLocateCanvasBuf->data + y * stride);
            const uint8_t *heat = s_nodeMapHeat + (size_t)y * s_locateMapW;
            for (int x = x0; x < x1; x++) {
                const uint8_t v = heat[x];
                if (!v) continue;
                // Fades in from nothing at the blob's edge and stops short of
                // opaque, so the streets under a hot spot still show.
                const int a = (v * 3 > 190) ? 190 : v * 3;
                uint8_t hr, hg, hb;
                nodeMapHeatColor(v, hr, hg, hb);
                const uint16_t p = px[x];
                const int r = ((p >> 11) & 0x1F) << 3;
                const int g = ((p >> 5) & 0x3F) << 2;
                const int b = (p & 0x1F) << 3;
                const int nr = r + (hr - r) * a / 255;
                const int ng = g + (hg - g) * a / 255;
                const int nb = b + (hb - b) * a / 255;
                px[x] = (uint16_t)(((nr >> 3) << 11) | ((ng >> 2) << 5) | (nb >> 3));
            }
        }
    }

    // A crisp dot on each node, so single nodes are pinpointed rather than
    // only implied by their blob. Outlines first, then cores, so one node's
    // outline never cuts into a neighbour's core.
#if HAS_UI_THEMES
    static constexpr int kRingR2 = 8;
    static constexpr int kCoreR2 = 3;
    static constexpr uint16_t kRingPx = 0x10C5;   // near-black navy
    static constexpr uint16_t kCorePx = 0xFFFF;
#else
    // A black core in a white ring, which is what separates it from the
    // dithered map.
    static constexpr int kRingR2 = 25;
    static constexpr int kCoreR2 = 10;
    static constexpr uint16_t kRingPx = 0xFFFF;
    static constexpr uint16_t kCorePx = 0x0000;
#endif
    for (int pass = 0; pass < 2; pass++) {
        const int r2 = pass ? kCoreR2 : kRingR2;
        const uint16_t color = pass ? kCorePx : kRingPx;
        const int r = (int)ceilf(sqrtf((float)r2));
        for (int i = 0; i < s_nodeMapPointCount; i++) {
            if (s_nodeMapScreenX[i] == INT16_MIN) continue;
            const int cx = s_nodeMapScreenX[i];
            const int cy = s_nodeMapScreenY[i];
            const int dy0 = max(y0, cy - r);
            const int dy1 = min(y1 - 1, cy + r);
            const int dx0 = max(x0, cx - r);
            const int dx1 = min(x1 - 1, cx + r);
            for (int y = dy0; y <= dy1; y++) {
                uint16_t *px = (uint16_t *)(s_nodeLocateCanvasBuf->data + y * stride);
                for (int x = dx0; x <= dx1; x++) {
                    const int ddx = x - cx;
                    const int ddy = y - cy;
                    if (ddx * ddx + ddy * ddy <= r2) px[x] = color;
                }
            }
        }
    }
}

// Frames every node: the closest zoom at which their bounding box fits inside
// the viewport with a margin, centred on it. Does not try to handle a set of
// nodes straddling the antimeridian, which frames as the long way round.
static void nodeMapFitAll() {
    if (s_locateMapW <= 0 || s_locateMapH <= 0) return;
    // Close enough to see streets, without opening a lone node at building level.
    static constexpr int kFitZoomMax = 15;
    static constexpr int kFitMargin = 28;

    if (s_nodeMapPointCount == 0) {
        // Nothing to frame. Our own node if it has a position, else the world.
        if (s_locateHasPin) {
            s_nodeLocateZoom = kNodeLocateZoomDefault;
            nodeLocateLatLonToWorld(s_locateNodeLat, s_locateNodeLon,
                                    s_nodeLocateZoom, s_nodeLocateCenterWorldX,
                                    s_nodeLocateCenterWorldY);
        } else {
            s_nodeLocateZoom = kNodeLocateZoomMin;
            nodeLocateLatLonToWorld(0.0, 0.0, s_nodeLocateZoom,
                                    s_nodeLocateCenterWorldX, s_nodeLocateCenterWorldY);
        }
        nodeLocateNormalizeCenter();
        nodeLocateRequestLiveTiles(0, true);
        return;
    }

    double minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;
    for (int i = 0; i < s_nodeMapPointCount; i++) {
        double wx = 0.0;
        double wy = 0.0;
        nodeLocateLatLonToWorld(s_nodeMapPoints[i].lat, s_nodeMapPoints[i].lon, 0, wx, wy);
        if (i == 0 || wx < minX) minX = wx;
        if (i == 0 || wx > maxX) maxX = wx;
        if (i == 0 || wy < minY) minY = wy;
        if (i == 0 || wy > maxY) maxY = wy;
    }

    const double fitW = (double)max(1, s_locateMapW - 2 * kFitMargin);
    const double fitH = (double)max(1, s_locateMapH - 2 * kFitMargin);
    const int zoom = mapFitZoom(maxX - minX, maxY - minY, fitW, fitH,
                                kNodeLocateZoomMin, kFitZoomMax);
    s_nodeLocateZoom = zoom;
    const double scale = ldexp(1.0, zoom);
    s_nodeLocateCenterWorldX = (minX + maxX) * 0.5 * scale;
    s_nodeLocateCenterWorldY = (minY + maxY) * 0.5 * scale;
    nodeLocateNormalizeCenter();
    nodeLocateRequestLiveTiles(0, true);
}

// Contacts -> Map. Every contact whose adverts carry a position, at once.
static void openNodesMapModal() {
    // Checked before the points are touched: they belong to an open map.
    if (!s_rootScreen || s_nodeLocateModal || s_nodeLocateBackdrop) return;
    s_nodeMapPointCount = 0;
    const int total = the_mesh.contactCount();
    ContactInfo ci;
    for (int i = 0; i < total && s_nodeMapPointCount < (int)MAX_CONTACTS; i++) {
        if (!the_mesh.contactAt(i, ci)) continue;
        if (!mapPosE6Valid(ci.gps_lat, ci.gps_lon)) continue;
        s_nodeMapPoints[s_nodeMapPointCount].lat = (float)mapE6ToDeg(ci.gps_lat);
        s_nodeMapPoints[s_nodeMapPointCount].lon = (float)mapE6ToDeg(ci.gps_lon);
        s_nodeMapPointCount++;
    }
    const int located = s_nodeMapPointCount;

    char titleBuf[48];
    snprintf(titleBuf, sizeof(titleBuf), TR("Contact map: %d located"), located);
    if (!nodeLocateBuildModal(titleBuf, true)) {
        s_nodeMapPointCount = 0;
        return;
    }
    s_nodeMapHeatZoom = -1;
    s_nodeLocateHasPixels = false;
    nodeMapLoadSelfPin();
    if (s_nodeLocateCanvasBuf) {
        nodeMapFitAll();
    } else {
        nodeLocateUpdateLiveMarker();
    }
}

// ── GPS feed ─────────────────────────────────────────────────────────────────
// Runs on loopTask every pass, as camillia-mt's core service did: drains the
// GPS UART, and hands each fresh fix to McMesh for adverts and the map's pin.
static constexpr uint32_t kSelfPositionPushMs = 5000UL;

static void serviceGpsPosition(uint32_t nowMs) {
    gpsLoop();
    static uint32_t sLastPushMs = 0;
    if (sLastPushMs != 0 && (uint32_t)(nowMs - sLastPushMs) < kSelfPositionPushMs) return;
    sLastPushMs = nowMs ? nowMs : 1;
    if (!gpsHasFix() || (gpsLatI() == 0 && gpsLonI() == 0)) return;
    the_mesh.setSelfPosition(mapE7ToE6(gpsLatI()), mapE7ToE6(gpsLonI()));
}

// ── Location menu ────────────────────────────────────────────────────────────
// GPS on/off and whether adverts carry our position. Raised from Contacts and
// from the map with G.
enum : int { LOCATION_MENU_GPS = 0, LOCATION_MENU_SHARE, LOCATION_MENU_COUNT };

static void openLocationMenu(int initialSel = 0);

static void onLocationMenuPicked(int idx) {
    if (idx == LOCATION_MENU_GPS) {
        const bool on = !the_mesh.gpsEnabled();
        the_mesh.setGpsEnabled(on);
        gpsSetEnabled(on);
        // A position from before the GPS went off would go stale in adverts.
        if (!on) the_mesh.setSelfPosition(0, 0);
    } else if (idx == LOCATION_MENU_SHARE) {
        the_mesh.setShareLocation(!the_mesh.shareLocation());
    }
    openLocationMenu(idx);
}

static void openLocationMenu(int initialSel) {
    static char title[96];
    int32_t latE6 = 0, lonE6 = 0;
    if (!gpsIsEnabled()) {
        snprintf(title, sizeof(title), "%s\n%s", TR("Location"), TR("GPS off"));
    } else if (gpsHasFix()) {
        snprintf(title, sizeof(title), "%s\n%.5f, %.5f (%u sats)", TR("Location"),
                 (double)gpsLatI() / 1e7, (double)gpsLonI() / 1e7, (unsigned)gpsSats());
    } else if (the_mesh.selfPosition(latE6, lonE6)) {
        snprintf(title, sizeof(title), "%s\n%s %.5f, %.5f", TR("Location"), TR("Last fix"),
                 mapE6ToDeg(latE6), mapE6ToDeg(lonE6));
    } else {
        snprintf(title, sizeof(title), "%s\n%s", TR("Location"), TR("Searching for GPS fix..."));
    }
    static const char *labels[LOCATION_MENU_COUNT];
    labels[LOCATION_MENU_GPS] = the_mesh.gpsEnabled() ? TR("(G)PS: on") : TR("(G)PS: off");
    labels[LOCATION_MENU_SHARE] = the_mesh.shareLocation() ? TR("(S)hare in adverts: on")
                                                           : TR("(S)hare in adverts: off");
    openPickMenu(title, labels, LOCATION_MENU_COUNT, "gs", onLocationMenuPicked, initialSel);
}

// ── Keys ─────────────────────────────────────────────────────────────────────
// Keys while the map is up. True when taken (all of them). rawKey is the key
// before j/k became list navigation, so they can pan here.
static bool handleNodeLocateKey(int k, char rawKey) {
    if (!s_nodeLocateModal) return false;
    // Nothing to interact with, so every key that could mean "done" closes it.
    if (isModalCloseKey(k) || k == KEY_ENTER || k == KEY_ROLLER) {
        closeNodeLocateModal();
        return true;
    }
    // Raw-key controls: i/j/k/l pans, m/n zooms.
    const int step = 24;   // about a fifth of the map box per press
    switch (rawKey) {
        case 'i': case 'I': nodeLocatePanBy(0,  step); return true;   // up
        case 'k': case 'K': nodeLocatePanBy(0, -step); return true;   // down
        case 'j': case 'J': nodeLocatePanBy( step, 0); return true;   // left
        case 'l': case 'L': nodeLocatePanBy(-step, 0); return true;   // right
        case 'm': case 'M': nodeLocateZoomStep(1);  return true;      // in
        case 'n': case 'N': nodeLocateZoomStep(-1); return true;      // out
        default: break;
    }
    // Pan with the trackball or arrows, zoom with page keys or +/-, recentre
    // with H or C (on the contact map, on this node at zoom 10), go back to
    // the opening view with Space, and G for the Location menu.
    switch (k) {
        case KEY_SCROLL_UP: nodeLocatePanBy(0,  step); break;
        case KEY_SCROLL_DN: nodeLocatePanBy(0, -step); break;
        case KEY_PREV_CHAN: nodeLocatePanBy( step, 0); break;
        case KEY_NEXT_CHAN: nodeLocatePanBy(-step, 0); break;
        case KEY_PAGE_UP:   nodeLocateZoomStep(1);  break;
        case KEY_PAGE_DN:   nodeLocateZoomStep(-1); break;
        case '+': case '=': nodeLocateZoomStep(1);  break;
        case '-': case '_': nodeLocateZoomStep(-1); break;
        case 'h': case 'H':
        case 'c': case 'C': nodeLocateCenterOnNode(); break;
        case 'g': case 'G': openLocationMenu(); break;
        case ' ':
            if (s_nodeLocateAllNodes) {
                nodeMapFitAll();
            } else {
                s_nodeLocateZoom = kNodeLocateZoomDefault;
                nodeLocateCenterOnNode();
            }
            break;
        default: break;
    }
    return true;
}
