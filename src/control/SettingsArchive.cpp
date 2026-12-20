#include "control/SettingsArchive.h"

#include <miniz.h>
#include <stdexcept>

namespace settings_archive
{
    namespace
    {
        bool supported(const std::string &name)
        {
            return name == "cameras.json" || name == "robot.json" || name == "global.json";
        }
    }

    std::vector<uint8_t> pack(const nlohmann::json &files)
    {
        mz_zip_archive archive{};
        if (!mz_zip_writer_init_heap(&archive, 0, 1024 * 1024))
            throw std::runtime_error("Unable to initialize settings ZIP");
        for (const auto &[name, value] : files.items())
        {
            if (!supported(name) || !value.is_object())
            {
                mz_zip_writer_end(&archive);
                throw std::invalid_argument("Unsupported settings file: " + name);
            }
            const auto data = value.dump(2);
            if (!mz_zip_writer_add_mem(&archive, name.c_str(), data.data(), data.size(), MZ_DEFAULT_COMPRESSION))
            {
                mz_zip_writer_end(&archive);
                throw std::runtime_error("Unable to add settings to ZIP");
            }
        }
        void *buffer = nullptr;
        size_t size = 0;
        const bool ok = mz_zip_writer_finalize_heap_archive(&archive, &buffer, &size);
        mz_zip_writer_end(&archive);
        if (!ok || !buffer)
        {
            if (buffer) mz_free(buffer);
            throw std::runtime_error("Unable to finalize settings ZIP");
        }
        std::vector<uint8_t> result(static_cast<uint8_t *>(buffer), static_cast<uint8_t *>(buffer) + size);
        mz_free(buffer);
        return result;
    }

    nlohmann::json unpack(const std::vector<uint8_t> &archive)
    {
        if (archive.empty() || archive.size() > 1024 * 1024)
            throw std::invalid_argument("Settings archive is empty or too large");
        mz_zip_archive zip{};
        if (!mz_zip_reader_init_mem(&zip, archive.data(), archive.size(), 0))
            throw std::invalid_argument("Invalid settings ZIP");
        nlohmann::json files = nlohmann::json::object();
        for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); ++i)
        {
            if (mz_zip_reader_is_file_a_directory(&zip, i))
                continue;
            char name[128]{};
            if (!mz_zip_reader_get_filename(&zip, i, name, sizeof(name)) || !supported(name) ||
                files.contains(name))
            {
                mz_zip_reader_end(&zip);
                throw std::invalid_argument("Unsupported or duplicate settings file");
            }
            size_t size = 0;
            mz_zip_archive_file_stat stat{};
            if (!mz_zip_reader_file_stat(&zip, i, &stat) || stat.m_uncomp_size > 1024 * 1024)
            {
                mz_zip_reader_end(&zip);
                throw std::invalid_argument("Settings file is too large");
            }
            void *data = mz_zip_reader_extract_to_heap(&zip, i, &size, 0);
            if (!data)
            {
                mz_zip_reader_end(&zip);
                throw std::invalid_argument("Unable to extract settings file");
            }
            try
            {
                auto value = nlohmann::json::parse(static_cast<char *>(data), static_cast<char *>(data) + size);
                if (!value.is_object())
                    throw std::invalid_argument("Settings file must contain a JSON object");
                files[name] = std::move(value);
            }
            catch (...)
            {
                mz_free(data);
                mz_zip_reader_end(&zip);
                throw;
            }
            mz_free(data);
        }
        mz_zip_reader_end(&zip);
        if (files.empty())
            throw std::invalid_argument("Settings archive contains no supported files");
        return files;
    }
}
