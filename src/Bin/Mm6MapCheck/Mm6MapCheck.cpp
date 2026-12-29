#include <cstdio>
#include <exception>
#include <memory>
#include <string>
#include <string_view>

#include "Engine/Snapshots/CompositeSnapshots.h"

#include "Utility/Streams/FileInputStream.h"
#include "Utility/String/Format.h"

// Reads unpacked MM6 .odm and .blv files with the engine's own code. Fails if any file isn't consumed to the last byte.
int main(int argc, char **argv) {
    int failed = 0;
    for (int i = 1; i < argc; i++) {
        try {
            FileInputStream stream(argv[i]);
            std::string summary;
            if (std::string_view(argv[i]).ends_with(".blv")) {
                IndoorLocation_MM7 map;
                deserializeMm6(stream, &map);
                summary = fmt::format("{} sectors, {} faces, {} decorations, {} spawns", map.sectors.size(), map.faces.size(),
                                      map.decorations.size(), map.spawnPoints.size());
            } else {
                auto map = std::make_unique<OutdoorLocation_MM7>();
                deserializeMm6(stream, map.get());
                size_t faces = 0;
                for (const BSPModelExtras_MM7 &model : map->modelExtras)
                    faces += model.faces.size();
                summary = fmt::format("{} models, {} faces, {} decorations, {} spawns", map->models.size(), faces,
                                      map->decorations.size(), map->spawnPoints.size());
            }

            char extra;
            bool consumed = stream.read(&extra, 1) == 0;
            std::printf("%s %s: %s\n", consumed ? "ok  " : "FAIL", argv[i], summary.c_str());
            failed += !consumed;
        } catch (const std::exception &e) {
            std::printf("FAIL %s: %s\n", argv[i], e.what());
            failed++;
        }
    }
    std::printf("%d of %d failed\n", failed, argc - 1);
    return failed != 0;
}
