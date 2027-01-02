#include "control/ReplayRecorder.h"

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <sstream>
#include <stdexcept>

namespace {
    void u16(std::vector<uint8_t>& out, uint16_t value) {
        for (int shift = 0; shift < 16; shift += 8)
            out.push_back(static_cast<uint8_t>(value >> shift));
    }
    void u32(std::vector<uint8_t>& out, uint32_t value) {
        for (int shift = 0; shift < 32; shift += 8)
            out.push_back(static_cast<uint8_t>(value >> shift));
    }
    void tag(std::vector<uint8_t>& out, const char* value) {
        out.insert(out.end(), value, value + 4);
    }
    void set32(std::vector<uint8_t>& out, size_t pos, uint32_t value) {
        for (int shift = 0; shift < 32; shift += 8)
            out[pos++] = static_cast<uint8_t>(value >> shift);
    }
    size_t chunk(std::vector<uint8_t>& out, const char* name) {
        tag(out, name);
        size_t pos = out.size();
        u32(out, 0);
        return pos;
    }
    void end(std::vector<uint8_t>& out, size_t pos) {
        set32(out, pos, static_cast<uint32_t>(out.size() - pos - 4));
    }
    void align(std::vector<uint8_t>& out) {
        if (out.size() & 1) out.push_back(0);
    }
    std::vector<uint8_t> readFile(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) return {};
        const auto size = file.tellg();
        if (size < 0) throw std::runtime_error("Unable to size replay log");
        std::vector<uint8_t> data(static_cast<size_t>(size));
        file.seekg(0);
        if (!data.empty() && !file.read(reinterpret_cast<char*>(data.data()), data.size()))
            throw std::runtime_error("Unable to read replay log");
        return data;
    }
    bool validId(const std::string& id) {
        return !id.empty() && id != "." && id != ".." &&
               id.find_first_of("/\\") == std::string::npos;
    }
    bool validName(const std::string& name) {
        return validId(name) && name.size() > 7 && name.substr(name.size() - 7) == ".replay";
    }
    std::string timestamp() {
        const auto now = std::chrono::system_clock::now();
        const auto value = std::chrono::system_clock::to_time_t(now);
        std::tm time{};
#ifdef _WIN32
        gmtime_s(&time, &value);
#else
        gmtime_r(&value, &time);
#endif
        std::ostringstream out;
        out << std::put_time(&time, "%Y-%m-%d_%H-%M-%S");
        return out.str();
    }
    void add(mz_zip_archive& zip, const std::string& name, const std::vector<uint8_t>& bytes) {
        if (!mz_zip_writer_add_mem(&zip, name.c_str(), bytes.data(), bytes.size(),
                                   MZ_DEFAULT_COMPRESSION))
            throw std::runtime_error("Unable to add replay file: " + name);
    }
}  // namespace

cv::Size replay_format::resolution(int width, int height) {
    if (width <= 0 || height <= 0) return {};
    const double scale = std::min(512.0 / width, 320.0 / height);
    return {std::max(1, static_cast<int>(std::lround(width * scale))),
            std::max(1, static_cast<int>(std::lround(height * scale)))};
}

std::vector<uint8_t> replay_format::jpeg(const cv::Mat& image, cv::Size size) {
    if (image.empty() || size.width <= 0 || size.height <= 0) return {};
    cv::Mat resized;
    if (image.size() != size)
        cv::resize(image, resized, size);
    else
        resized = image;
    std::vector<uint8_t> output;
    if (!cv::imencode(".jpg", resized, output, {cv::IMWRITE_JPEG_QUALITY, 40}))
        throw std::runtime_error("Unable to encode replay frame");
    return output;
}

std::vector<uint8_t> replay_format::avi(const std::vector<std::vector<uint8_t>>& frames, int width,
                                        int height, int fps) {
    if (width <= 0 || height <= 0) throw std::invalid_argument("Invalid replay resolution");
    fps = std::clamp(fps, 1, 120);
    std::vector<uint8_t> out;
    tag(out, "RIFF");
    u32(out, 0);
    tag(out, "AVI ");
    const auto hdrl = chunk(out, "LIST");
    tag(out, "hdrl");
    const auto avih = chunk(out, "avih");
    u32(out, 1000000 / fps);
    u32(out, 0);
    u32(out, 0);
    u32(out, 0x10);
    u32(out, static_cast<uint32_t>(frames.size()));
    u32(out, 0);
    u32(out, 1);
    u32(out, 0);
    u32(out, width);
    u32(out, height);
    u32(out, 0);
    u32(out, 0);
    u32(out, 0);
    u32(out, 0);
    end(out, avih);
    const auto strl = chunk(out, "LIST");
    tag(out, "strl");
    const auto strh = chunk(out, "strh");
    tag(out, "vids");
    tag(out, "MJPG");
    u32(out, 0);
    u32(out, 0);
    u32(out, 0);
    u32(out, 1);
    u32(out, fps);
    u32(out, 0);
    u32(out, static_cast<uint32_t>(frames.size()));
    u32(out, 0);
    u32(out, 0);
    u32(out, 0);
    u16(out, 0);
    u16(out, 0);
    u16(out, static_cast<uint16_t>(width));
    u16(out, static_cast<uint16_t>(height));
    end(out, strh);
    const auto strf = chunk(out, "strf");
    u32(out, 40);
    u32(out, width);
    u32(out, height);
    u16(out, 1);
    u16(out, 24);
    tag(out, "MJPG");
    u32(out, width * height * 3);
    u32(out, 0);
    u32(out, 0);
    u32(out, 0);
    u32(out, 0);
    end(out, strf);
    end(out, strl);
    end(out, hdrl);
    const auto movi = chunk(out, "LIST");
    tag(out, "movi");
    std::vector<uint32_t> offsets;
    for (const auto& frame : frames) {
        offsets.push_back(static_cast<uint32_t>(out.size() - (movi + 4)));
        const auto pos = chunk(out, "00dc");
        out.insert(out.end(), frame.begin(), frame.end());
        end(out, pos);
        align(out);
    }
    end(out, movi);
    const auto idx = chunk(out, "idx1");
    for (size_t i = 0; i < frames.size(); ++i) {
        tag(out, "00dc");
        u32(out, 0x10);
        u32(out, offsets[i]);
        u32(out, static_cast<uint32_t>(frames[i].size()));
    }
    end(out, idx);
    set32(out, 4, static_cast<uint32_t>(out.size() - 8));
    return out;
}

std::vector<uint8_t> replay_format::gzip(const std::vector<uint8_t>& bytes) {
    size_t size = 0;
    static const uint8_t empty = 0;
    void* data =
        tdefl_compress_mem_to_heap(bytes.empty() ? &empty : bytes.data(), bytes.size(), &size, 0);
    if (!data) throw std::runtime_error("Unable to compress replay log");
    std::vector<uint8_t> result{0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 0xff};
    auto* raw = static_cast<uint8_t*>(data);
    result.insert(result.end(), raw, raw + size);
    mz_free(data);
    u32(result, mz_crc32(MZ_CRC32_INIT, bytes.data(), bytes.size()));
    u32(result, static_cast<uint32_t>(bytes.size()));
    return result;
}

ReplayRecorder::ReplayRecorder(std::filesystem::path directory, std::filesystem::path logPath)
    : directory(std::move(directory)), logPath(std::move(logPath)) {}

void ReplayRecorder::setMemoryLimitMb(size_t megabytes) {
    std::lock_guard lock(mutex);
    memoryLimit = megabytes * 1024 * 1024;
    for (auto& [id, camera] : cameras) {
        (void)id;
        trim(camera);
    }
}

void ReplayRecorder::setStateProvider(StateProvider provider) {
    std::lock_guard lock(mutex);
    stateProvider = std::move(provider);
}

void ReplayRecorder::activate(const std::string& id) {
    if (!validId(id)) throw std::invalid_argument("Invalid replay camera ID");
    std::lock_guard lock(mutex);
    cameras.try_emplace(id);
}

void ReplayRecorder::deactivate(const std::string& id) {
    std::lock_guard lock(mutex);
    cameras.erase(id);
}

void ReplayRecorder::trim(Camera& camera) {
    while (!camera.frames.empty() && camera.bytes > memoryLimit) {
        camera.bytes -= camera.frames.front()->size;
        camera.frames.pop_front();
    }
}

void ReplayRecorder::frame(const std::string& id, const cv::Mat& image, double time,
                           const nlohmann::json& state) {
    if (image.empty() || !std::isfinite(time)) return;
    const cv::Size size = replay_format::resolution(image.cols, image.rows);
    auto jpeg = replay_format::jpeg(image, size);
    std::lock_guard lock(mutex);
    const auto found = cameras.find(id);
    if (found == cameras.end()) return;
    auto& camera = found->second;
    auto frameState = state.is_object() ? state : nlohmann::json::object();
    frameState["frameIndex"] = camera.index++;
    frameState["time"] = time;
    frameState["camera"] = frameState.value("camera", nlohmann::json::object());
    frameState["device"] =
        stateProvider ? stateProvider() : frameState.value("device", nlohmann::json(nullptr));
    frameState["fieldLayout"] = frameState.value("fieldLayout", nlohmann::json(nullptr));
    frameState["targets"] = frameState.value("targets", nlohmann::json::array());
    frameState["robotPose"] = frameState.value("robotPose", nlohmann::json(nullptr));
    if (frameState["robotPose"].is_object() && frameState["robotPose"].contains("x")) {
        auto raw = frameState["robotPose"];
        nlohmann::json pose = nlohmann::json::object();
        for (const char* key : {"x", "y", "z", "roll", "pitch", "yaw"})
            if (raw.contains(key)) pose[key] = raw.at(key);
        raw["pose"] = std::move(pose);
        frameState["robotPose"] = std::move(raw);
    }
    frameState["rawRobotPose"] = frameState.value("rawRobotPose", nlohmann::json(nullptr));
    auto encoded = nlohmann::json::to_msgpack(frameState);
    const size_t bytes = jpeg.size() + encoded.size() + sizeof(Frame);
    if (bytes > memoryLimit) return;
    camera.frames.push_back(std::make_shared<Frame>(
        Frame{std::move(jpeg), std::move(encoded), time, size.width, size.height, bytes}));
    camera.bytes += bytes;
    trim(camera);
}

nlohmann::json ReplayRecorder::record(double seconds) {
    if (!std::isfinite(seconds) || seconds <= 0 || seconds > 3600)
        throw std::invalid_argument("Replay duration must be between 0 and 3600 seconds");
    std::lock_guard archiveLock(archiveMutex);
    struct Capture {
        std::vector<std::shared_ptr<Frame>> frames;
    };
    std::unordered_map<std::string, Capture> captures;
    {
        std::lock_guard lock(mutex);
        for (auto& [id, camera] : cameras) {
            auto& capture = captures[id];
            if (camera.frames.empty()) continue;
            const double end = camera.frames.back()->time;
            for (const auto& frame : camera.frames)
                if (frame->time >= end - seconds) capture.frames.push_back(frame);
        }
    }
    std::filesystem::create_directories(directory);
    const auto base = timestamp();
    std::filesystem::path path;
    for (unsigned int index = 0;; ++index) {
        const auto name = base + (index ? "-" + std::to_string(index) : "") + ".replay";
        path = directory / name;
        if (!std::filesystem::exists(path)) break;
    }
    auto temporary = path;
    temporary += ".tmp";
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_file(&zip, temporary.string().c_str(), 0))
        throw std::runtime_error("Unable to create replay ZIP");
    try {
        add(zip, "goatvision.log.gz", replay_format::gzip(readFile(logPath)));
        for (auto& [id, capture] : captures) {
            std::vector<uint8_t> states;
            std::vector<std::vector<uint8_t>> frames;
            if (capture.frames.empty()) {
                add(zip, id + ".avi", replay_format::avi({}, 512, 320, 30));
                add(zip, id + ".msgpackl", states);
                continue;
            }
            const auto& first = *capture.frames.front();
            int width = first.width, height = first.height;
            for (const auto& frame : capture.frames) {
                auto state = nlohmann::json::from_msgpack(frame->state);
                state["frameIndex"] = frames.size();
                const auto encoded = nlohmann::json::to_msgpack(state);
                states.insert(states.end(), encoded.begin(), encoded.end());
                frames.push_back(frame->jpeg);
                if (frame->width != width || frame->height != height) {
                    width = std::max(width, frame->width);
                    height = std::max(height, frame->height);
                }
            }
            // AVI uses a single stream header; preserve aspect by padding when a camera mode
            // changes.
            if (width != first.width || height != first.height) {
                for (size_t index = 0; index < frames.size(); ++index) {
                    const auto& frame = *capture.frames[index];
                    if (frame.width == width && frame.height == height) continue;
                    cv::Mat image = cv::imdecode(frames[index], cv::IMREAD_COLOR);
                    cv::Mat canvas(height, width, image.type(), cv::Scalar(0, 0, 0));
                    const double scale = std::min(static_cast<double>(width) / frame.width,
                                                  static_cast<double>(height) / frame.height);
                    const int w = std::max(1, static_cast<int>(std::lround(frame.width * scale)));
                    const int h = std::max(1, static_cast<int>(std::lround(frame.height * scale)));
                    cv::resize(image, image, {w, h});
                    image.copyTo(canvas(cv::Rect((width - w) / 2, (height - h) / 2, w, h)));
                    frames[index] = replay_format::jpeg(canvas, canvas.size());
                }
            }
            const double span = capture.frames.back()->time - capture.frames.front()->time;
            const int fps =
                span > 0
                    ? std::clamp(static_cast<int>(std::lround((frames.size() - 1) / span)), 1, 120)
                    : 30;
            add(zip, id + ".avi", replay_format::avi(frames, width, height, fps));
            add(zip, id + ".msgpackl", states);
        }
        if (!mz_zip_writer_finalize_archive(&zip))
            throw std::runtime_error("Unable to finalize replay ZIP");
    } catch (...) {
        mz_zip_writer_end(&zip);
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw;
    }
    mz_zip_writer_end(&zip);
    std::filesystem::rename(temporary, path);
    return get(path.filename().string());
}

std::filesystem::path ReplayRecorder::archivePath(const std::string& name) const {
    if (!validName(name)) throw std::invalid_argument("Invalid replay name");
    auto path = directory / name;
    if (!std::filesystem::is_regular_file(path)) throw std::invalid_argument("Replay not found");
    return path;
}

nlohmann::json ReplayRecorder::get(const std::string& name) const {
    const auto path = archivePath(name);
    const auto fileTime = std::filesystem::last_write_time(path);
    const auto modified = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        fileTime - decltype(fileTime)::clock::now() + std::chrono::system_clock::now());
    return {{"id", name},
            {"name", name},
            {"size", std::filesystem::file_size(path)},
            {"createdAt", std::chrono::duration<double>(modified.time_since_epoch()).count()}};
}

nlohmann::json ReplayRecorder::list() const {
    auto result = nlohmann::json::array();
    if (!std::filesystem::exists(directory)) return result;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const auto name = entry.path().filename().string();
        if (entry.is_regular_file() && validName(name)) result.push_back(get(name));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.at("name").template get<std::string>() > b.at("name").template get<std::string>();
    });
    return result;
}

void ReplayRecorder::remove(const std::string& name) const {
    std::filesystem::remove(archivePath(name));
}

std::vector<uint8_t> ReplayRecorder::read(const std::string& name) const {
    auto path = archivePath(name);
    return readFile(path);
}
