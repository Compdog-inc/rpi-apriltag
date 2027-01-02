#pragma once

#include <App.h>

#include <cstring>
#include <fstream>
#include <future>
#include <iostream>
#include <map>
#include <sstream>

#include "logger.h"

/* This is just a very simple and inefficient demo of async responses,
 * please do roll your own variant or use a database or Node.js's async
 * features instead of this really bad demo */
struct AsyncFileReader {
private:
    /* The cache we have in memory for this file */
    std::string cache;
    int cacheOffset;
    bool hasCache;

    /* The pending async file read (yes we only support one pending read) */
    std::function<void(std::string_view)> pendingReadCb;

    int fileSize;
    std::string fileName;
    std::ifstream fin;
    uWS::Loop* loop;

    std::shared_ptr<spdlog::logger> logger = Logger::get("AsyncFileReader");

public:
    /* Construct a demo async. file reader for fileName */
    AsyncFileReader(std::string fileName) : fileName(fileName) {
        fin.open(fileName, std::ios::binary);

        // get fileSize
        fin.seekg(0, fin.end);
        fileSize = fin.tellg();

        // logger->trace("File size is: {}", fileSize);

        // cache up 1 mb!
        cache.resize(1024 * 1024);

        // logger->trace("Caching 1 MB at offset = {}", 0);
        fin.seekg(0, fin.beg);
        fin.read(cache.data(), cache.length());
        cacheOffset = 0;
        hasCache = true;

        // get loop for thread

        loop = uWS::Loop::get();
    }

    /* Returns any data already cached for this offset */
    std::string_view peek(int offset) {
        /* Did we hit the cache? */
        if (hasCache && offset >= cacheOffset &&
            (static_cast<size_t>(offset - cacheOffset) < cache.length())) {
            /* Cache hit */
            // logger->trace("Cache hit!");

            // if (static_cast<size_t>(fileSize - offset) < cache.length())
            // {
            //     logger->trace("LESS THAN WHAT WE HAVE!");
            // }

            int chunkSize = std::min<int>(fileSize - offset, cache.length() - offset + cacheOffset);

            return std::string_view(cache.data() + offset - cacheOffset, chunkSize);
        } else {
            /* Cache miss */
            logger->trace("Cache miss at offset = {}, cacheOffset = {}, cache.length() = {}",
                          offset, cacheOffset, cache.length());
            return std::string_view(nullptr, 0);
        }
    }

    /* Asynchronously request more data at offset */
    void request(int offset, std::function<void(std::string_view)> cb) {
        // in this case, what do we do?
        // we need to queue up this chunk request and callback!
        // if queue is full, either block or close the connection via abort!
        if (!hasCache) {
            // already requesting a chunk!
            logger->error("Already requesting a chunk at offset = {}", offset);
            return;
        }

        // disable cache
        hasCache = false;

        auto future = std::async(std::launch::async, [this, cb, offset]() {
            logger->trace("ASYNC Caching 1 MB at offset = {}", offset);

            // den har stängts! öppna igen!
            if (!fin.good()) {
                fin.close();
                logger->trace("Reopening fin!");
                fin.open(fileName, std::ios::binary);
            }
            fin.seekg(offset, fin.beg);
            fin.read(cache.data(), cache.length());

            cacheOffset = offset;

            loop->defer([this, cb, offset]() {
                int chunkSize = std::min<int>(cache.length(), fileSize - offset);

                // båda dessa sker, wtf?
                if (chunkSize == 0) {
                    logger->error("Zero size chunk requested at offset = {}", offset);
                }

                if (static_cast<size_t>(chunkSize) != cache.length()) {
                    logger->warn(
                        "LESS THAN A CACHE 1 MB! chunkSize = {}, fileSize = {}, offset = {}",
                        chunkSize, fileSize, offset);
                }

                hasCache = true;
                cb(std::string_view(cache.data(), chunkSize));
            });
        });
    }

    /* Abort any pending async. request */
    void abort() {}

    int getFileSize() {
        return fileSize;
    }
};