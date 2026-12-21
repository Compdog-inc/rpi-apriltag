#pragma once

#include <filesystem>
#include <string>
#include <map>
#include <iostream>
#include <App.h>

#include "logger.h"

#include "AsyncFileReader.h"
#include "Middleware.h"

struct AsyncFileStreamer
{
private:
    std::shared_ptr<spdlog::logger> logger = Logger::get("AsyncFileStreamer");

public:
    std::map<std::string, AsyncFileReader *, std::less<>> asyncFileReaders;
    std::filesystem::path root;

    AsyncFileStreamer(std::filesystem::path root) : root(root)
    {
        // for all files in this path, init the map of AsyncFileReaders
        updateRootCache();
    }

    void updateRootCache()
    {
        // todo: if the root folder changes, we want to reload the cache
        for (auto &p : std::filesystem::recursive_directory_iterator(root))
        {
            if (!p.is_regular_file())
                continue;

            const std::string relativePath = p.path().lexically_relative(root).generic_string();
            const std::string url = "/" + relativePath;
            asyncFileReaders[url] = new AsyncFileReader(p.path().string());

            if (url == "/index.html")
                asyncFileReaders["/"] = new AsyncFileReader(p.path().string());
            else if (p.path().extension() == ".html")
                asyncFileReaders[url.substr(0, url.size() - 5)] = new AsyncFileReader(p.path().string());
        }
    }

    ~AsyncFileStreamer()
    {
        for (const auto &[url, reader] : asyncFileReaders)
        {
            (void)url;
            delete reader;
        }
    }

    template <bool SSL>
    void streamFile(uWS::HttpResponse<SSL> *res, uWS::HttpRequest *req)
    {
        std::string_view url = req->getUrl();

        auto it = asyncFileReaders.find(url);
        if (it == asyncFileReaders.end() && url.size() > 1 && url.back() == '/')
            it = asyncFileReaders.find(url.substr(0, url.size() - 1));
        if (it == asyncFileReaders.end())
        {
            logger->error("Did not find file: {}", url);
            res->writeStatus("404 Not Found");

            auto itNotFound = asyncFileReaders.find("/404.html");
            if (itNotFound != asyncFileReaders.end())
            {
                res->writeHeader("Content-Type", "text/html");
                streamFile(res, itNotFound->second);
            }
            else
            {
                logger->warn("Couldn't find 404.html, returning empty response");
                res->end();
            }
        }
        else
        {
            serveFile(res, req);
            streamFile(res, it->second);
        }
    }

    template <bool SSL>
    void headFile(uWS::HttpResponse<SSL> *res, uWS::HttpRequest *req)
    {
        std::string_view url = req->getUrl();

        auto it = asyncFileReaders.find(url);
        if (it == asyncFileReaders.end() && url.size() > 1 && url.back() == '/')
            it = asyncFileReaders.find(url.substr(0, url.size() - 1));

        if (it == asyncFileReaders.end())
        {
            logger->error("Did not find file: {}", url);
            res->writeStatus("404 Not Found")->end();
            return;
        }

        AsyncFileReader *reader = it->second;

        const auto fileSize = reader->getFileSize();

        serveFile(res, req)
            ->endWithoutBody(static_cast<size_t>(fileSize));
    }

    template <bool SSL>
    static void streamFile(uWS::HttpResponse<SSL> *res, AsyncFileReader *asyncFileReader)
    {
        /* Peek from cache */
        std::string_view chunk = asyncFileReader->peek(res->getWriteOffset());
        auto remaining_data = asyncFileReader->getFileSize() - res->getWriteOffset();
        if (!chunk.length() || res->tryEnd(chunk, remaining_data).first)
        {
            /* Request new chunk */
            // todo: we need to abort this callback if peer closed!
            // this also means Loop::defer needs to support aborting (functions should embedd an atomic boolean abort or something)

            // Loop::defer(f) -> integer
            // Loop::abort(integer)

            // hmm? no?

            // us_socket_up_ref eftersom vi delar ägandeskapet

            if (chunk.length() < remaining_data)
            {
                asyncFileReader->request(res->getWriteOffset(), [res, asyncFileReader](std::string_view chunk)
                                         {
                    // check if we were closed in the mean time
                    //if (us_socket_is_closed()) {
                        // free it here
                        //return;
                    //}

                    /* We were aborted for some reason */
                    if (!chunk.length()) {
                        // todo: make sure to check for is_closed internally after all callbacks!
                        res->close();
                    } else {
                        AsyncFileStreamer::streamFile(res, asyncFileReader);
                    } });
            }
        }
        else
        {
            /* We failed writing everything, so let's continue when we can */
            res->onWritable([res, asyncFileReader](int offset)
                            {
                (void)offset;
                // här kan skiten avbrytas!

                AsyncFileStreamer::streamFile(res, asyncFileReader);
                // todo: I don't really know what this is supposed to mean?
                return false; })
                ->onAborted([]()
                            {
                                auto logger = Logger::get("AsyncFileStreamer");
                                 logger->error("ABORTED!"); });
        }
    }
};