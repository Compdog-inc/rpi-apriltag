#pragma once

#include <App.h>
#include <string>
#include <algorithm>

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
    res->writeStatus(uWS::HTTP_200_OK);

    if (hasExt(req->getUrl(), ".svg"))
    {
        res->writeHeader("Content-Type", "image/svg+xml");
    }
    else if (hasExt(req->getUrl(), ".html"))
    {
        res->writeHeader("Content-Type", "text/html");
    }
    else if (hasExt(req->getUrl(), ".js"))
    {
        res->writeHeader("Content-Type", "application/javascript");
    }
    else if (hasExt(req->getUrl(), ".css"))
    {
        res->writeHeader("Content-Type", "text/css");
    }
    else if (hasExt(req->getUrl(), ".png"))
    {
        res->writeHeader("Content-Type", "image/png");
    }
    else if (hasExt(req->getUrl(), ".jpg") || hasExt(req->getUrl(), ".jpeg"))
    {
        res->writeHeader("Content-Type", "image/jpeg");
    }

    return res;
}