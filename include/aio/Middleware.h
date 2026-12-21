#pragma once

#include <App.h>
#include <string>
#include <algorithm>
#include "logger.h"

/* Middleware to fill out content-type */
inline bool hasExt(std::string_view file, std::string_view ext)
{
    if (ext.size() > file.size())
    {
        return false;
    }
    return std::equal(ext.rbegin(), ext.rend(), file.rbegin());
}

/* This should be a filter / middleware like app.use(handler) */
template <bool SSL>
uWS::HttpResponse<SSL> *serveFile(uWS::HttpResponse<SSL> *res, uWS::HttpRequest *req)
{
    auto logger = Logger::get("Middleware");
    res->writeStatus(uWS::HTTP_200_OK);

    if (hasExt(req->getUrl(), ".svg"))
    {
        logger->trace("Serving SVG file: {}", req->getUrl());
        res->writeHeader("Content-Type", "image/svg+xml");
    }
    else if (hasExt(req->getUrl(), ".html"))
    {
        logger->trace("Serving HTML file: {}", req->getUrl());
        res->writeHeader("Content-Type", "text/html");
    }
    else if (hasExt(req->getUrl(), ".txt"))
    {
        res->writeHeader("Content-Type", "text/plain");
    }
    else if (hasExt(req->getUrl(), ".js"))
    {
        logger->trace("Serving JS file: {}", req->getUrl());
        res->writeHeader("Content-Type", "application/javascript");
    }
    else if (hasExt(req->getUrl(), ".css"))
    {
        logger->trace("Serving CSS file: {}", req->getUrl());
        res->writeHeader("Content-Type", "text/css");
    }
    else if (hasExt(req->getUrl(), ".png"))
    {
        logger->trace("Serving PNG file: {}", req->getUrl());
        res->writeHeader("Content-Type", "image/png");
    }
    else if (hasExt(req->getUrl(), ".jpg") || hasExt(req->getUrl(), ".jpeg"))
    {
        logger->trace("Serving JPEG file: {}", req->getUrl());
        res->writeHeader("Content-Type", "image/jpeg");
    }
    else if (hasExt(req->getUrl(), ".ico"))
    {
        logger->trace("Serving ICO file: {}", req->getUrl());
        res->writeHeader("Content-Type", "image/x-icon");
    }
    else
    {
        const auto url = req->getUrl();
        if (url == "/" || url == "/dashboard" || url == "/settings" || url == "/matching" ||
            url == "/documentation" || url.rfind("/documentation/", 0) == 0)
            res->writeHeader("Content-Type", "text/html");
        else
            logger->trace("Serving file with unknown content type: {}", url);
    }

    return res;
}