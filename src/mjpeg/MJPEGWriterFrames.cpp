#include "mjpeg/MJPEGWriter.h"

void MJPEGWriter::registerCamera(const std::string& cameraId, const std::string& cameraName) {
    pthread_mutex_lock(&mutex_writer);
    cameraNames[cameraId] = cameraName;
    if (lastFrames.find(cameraId) == lastFrames.end()) {
        lastFrames[cameraId] = createDisconnectedFrame(cameraId, cameraName);
        ++frameVersions[cameraId];
        disconnectedFrames[cameraId] = true;
    }
    pthread_mutex_unlock(&mutex_writer);
}

void MJPEGWriter::unregisterCamera(const std::string& cameraId) {
    pthread_mutex_lock(&mutex_client);
    for (auto client = clients.begin(); client != clients.end();) {
        const auto mapped = clientCameraIds.find(*client);
        if (mapped != clientCameraIds.end() && mapped->second == cameraId) {
            SHUTDOWN_SOCKET(*client);
            CLOSE_SOCKET(*client);
            clientCameraIds.erase(mapped);
            clientFrameVersions.erase(*client);
            client = clients.erase(client);
        } else {
            ++client;
        }
    }
    pthread_mutex_unlock(&mutex_client);

    pthread_mutex_lock(&mutex_writer);
    cameraNames.erase(cameraId);
    lastFrames.erase(cameraId);
    frameVersions.erase(cameraId);
    disconnectedFrames.erase(cameraId);
    pthread_mutex_unlock(&mutex_writer);
}

void MJPEGWriter::write(const std::string& cameraId, Mat frame) {
    pthread_mutex_lock(&mutex_writer);

    if (!frame.empty()) {
        lastFrames[cameraId] = frame.clone();
        ++frameVersions[cameraId];
        disconnectedFrames[cameraId] = false;
    }

    pthread_mutex_unlock(&mutex_writer);
}

void MJPEGWriter::setProfiling(std::shared_ptr<pipeline_profiling::Aggregate> value) {
    pthread_mutex_lock(&mutex_writer);
    profiling = std::move(value);
    pthread_mutex_unlock(&mutex_writer);
}

void MJPEGWriter::setDisconnected(const std::string& cameraId, const std::string& cameraName) {
    pthread_mutex_lock(&mutex_writer);
    cameraNames[cameraId] = cameraName;
    lastFrames[cameraId] = createDisconnectedFrame(cameraId, cameraName);
    ++frameVersions[cameraId];
    disconnectedFrames[cameraId] = true;
    pthread_mutex_unlock(&mutex_writer);
}

Mat MJPEGWriter::createDisconnectedFrame(const std::string& cameraId,
                                         const std::string& cameraName) {
    Mat frame(480, 640, CV_8UC3, Scalar(10, 12, 16));
    putText(frame, "CAMERA NOT CONNECTED", Point(75, 215), FONT_HERSHEY_SIMPLEX, 1.0,
            Scalar(80, 120, 245), 2, LINE_AA);
    putText(frame, cameraName, Point(75, 265), FONT_HERSHEY_SIMPLEX, 0.65, Scalar(220, 220, 220), 1,
            LINE_AA);
    putText(frame, cameraId, Point(75, 305), FONT_HERSHEY_SIMPLEX, 0.45, Scalar(145, 150, 160), 1,
            LINE_AA);
    return frame;
}
