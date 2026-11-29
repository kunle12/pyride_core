/*
 *  DeviceController.h
 *  PyRIDE
 *
 *  Created by Xun Wang on 09/03/2012.
 *  Copyright 2012 Galaxy Network. All rights reserved.
 *
 */

#ifndef DEVICE_CONTROLLER_H
#define DEVICE_CONTROLLER_H

#ifdef __cplusplus

#include <ccrtp/rtp.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>
#ifdef OLD_NAO
#include <opus.h>
#else
#include <opus/opus.h>
#endif
#include "PyRideCommon.h"
#ifdef JPEG62
#include "jdatabufferdst.h"
#else
#include <jerror.h>
#include <jpeglib.h>
#endif

#define PYRIDE_SNAPSHOT_SAVE_DIRECTORY "recordings/cameras"

namespace pyride {
using namespace std;
using namespace ost;

typedef struct {
  std::string deviceID;
  std::string deviceName;
  std::string deviceLabel;
  bool shouldBeActive;
  int index;
} DeviceInfo;

typedef std::vector<DeviceInfo *> DeviceInfoList;

class DeviceController {
public:
  DeviceController();
  virtual ~DeviceController();

  virtual bool initDevice() { return false; }
  virtual void finiDevice() {}
  virtual bool start() { return true; }
  virtual bool stop() { return true; }
  bool isInitialised() { return isInitialised_; }
  bool isStreaming() { return isStreaming_; }

  DeviceInfo &deviceInfo() { return devInfo_; }
  std::string &deviceLabel() { return devInfo_.deviceLabel; }

protected:
  bool isInitialised_;
  // Written by the control/network path (start/stop) and read by the snapshot
  // path, which can run on the Python interpreter thread.
  std::atomic<bool> isStreaming_;
  int clientNo_;
  long packetStamp_;

  DeviceInfo devInfo_;

  RTPSession *streamSession_;

  bool getUDPSourcePorts(short &dataport, short &ctrlport);
  void dispatchData(const unsigned char *data, const int datalength);
};

class AudioDevice : public DeviceController {
public:
  AudioDevice();
  virtual ~AudioDevice();

  using DeviceController::start;
  using DeviceController::stop;

  virtual bool start(struct sockaddr_in &cAddr,
                     unsigned short cDataPort = PYRIDE_VIDEO_STREAM_BASE_PORT +
                                                2);
  virtual bool stop(struct sockaddr_in &cAddr,
                    unsigned short cDataPort = PYRIDE_VIDEO_STREAM_BASE_PORT +
                                               2);

  void getAudioSettings(AudioSettings &settings);

protected:
  AudioSettings aSettings_;

  virtual bool initWorkerThread() = 0;
  virtual void finiWorkerThread() = 0;

  bool setProcessParameters();

  void processAndSendAudioData(const signed short *data, const int nofSamples);

private:
  OpusEncoder *audioEncoder_;

  int maxEncodedDataSize_;
  int audioFrameSize_;
  unsigned char *encodedAudio_;
};

class VideoDeviceDataHandler {
public:
  VideoDeviceDataHandler() {}
  virtual ~VideoDeviceDataHandler() {}

  virtual void onSnapshotImage(const string &imageName) { (void)imageName; }
};

class VideoDevice : public DeviceController {
public:
  VideoDevice();
  virtual ~VideoDevice();

  using DeviceController::start;
  using DeviceController::stop;

  virtual bool start(struct sockaddr_in &cAddr,
                     unsigned short cDataPort = PYRIDE_VIDEO_STREAM_BASE_PORT,
                     int lease_seconds = 0);
  virtual bool stop(struct sockaddr_in &cAddr,
                    unsigned short cDataPort = PYRIDE_VIDEO_STREAM_BASE_PORT);

  // Stop streaming to every registered RTP destination for this device and
  // tear down the image subscription. Unlike stop(), this does not need the
  // original host:port. Exposed as PyRIDE.stopVideoStream() for an explicit
  // force-stop; a normal console Stop removes only its own destination.
  bool stopAll();

  // Remove destinations whose console lease has expired (a console that
  // crashed or lost the network). Destinations registered without a lease
  // (legacy clients) are never reaped. Called from the PyRIDE server timer.
  void reapExpiredLeases();

  // Refresh the lease of an already-registered destination without creating
  // it. Returns false when the destination is gone (force stop or expiry), so
  // a console heartbeat cannot resurrect a stopped stream.
  bool refreshLease(struct sockaddr_in &cAddr, unsigned short cDataPort,
                    int lease_seconds);

  // Describe the RTP destinations still registered for this device
  // ("host:port"). Empty once the device has stopped streaming.
  std::vector<std::string> activeDestinations() const;

  virtual bool setCameraParameter(int pid, int value) {
    (void)pid;
    (void)value;
    return true;
  }
  virtual void takeSnapshot(const VideoDeviceDataHandler *dataHandler) {
    (void)dataHandler;
  }

  void getVideoSettings(VideoSettings &settings);
  void setImageFormat(ImageFormat format) { vSettings_.format = format; }

protected:
  VideoSettings vSettings_;
  VideoDeviceDataHandler *dataHandler_;

  virtual bool getDefaultVideoSettings() { return true; }
  virtual bool initWorkerThread() = 0;
  virtual void finiWorkerThread() = 0;

  void processAndSendImageData(const unsigned char *imageData,
                               const int imageDataSize, ImageFormat format);
  void saveToJPEG(const unsigned char *imageData, const int imageDataSize,
                  ImageFormat format);

  void setProcessParameters();
  // Reconfigure the JPEG encoder for the dimensions of the frames actually
  // arriving from the camera source. No-op when the size is unchanged.
  void setImageSize(int width, int height);
  // Override the JPEG quality (1-100) used for RTP frames. 0 is ignored.
  void setJpegQuality(int quality);
  // Clear the registered RTP destinations (device init/teardown).
  void resetDestinations();

private:
  void configureImageProcessing();

  unsigned char *outBuffer_;
  int outBufferSize_;

#ifndef JPEG62
  unsigned char *jpegMemBuffer_;
  int jpegMemBufferSize_;
#endif

  struct jpeg_compress_struct cinfo_;
  struct jpeg_error_mgr jerr_;
  int imageWidth_;
  int imageHeight_;
  int imageSize_;
  int jpegQuality_;

  // RTP destinations currently registered for this video device. Tracking
  // them here makes start/stop idempotent: a console restart that re-issues
  // the same host:port must not create a duplicate destination (and thereby
  // leave the image subscription alive after the first stop).
  //
  // A destination may carry a lease: the dev console refreshes it while it
  // is watching, and reapExpiredLeases() drops it when the console dies.
  // Legacy clients register without a lease and are never reaped.
  struct DestinationLease {
    bool hasLease = false;
    std::chrono::steady_clock::time_point expiresAt;
  };
  std::map<std::pair<uint32_t, uint16_t>, DestinationLease> destinations_;
  // start/stop/stopAll/reap all mutate destinations_ from different threads
  // (the Python console thread and the server timer thread).
  mutable std::mutex destinationsMutex_;

  bool YUV422ToRGB24(unsigned char *dstData, int dstDataSize,
                     const unsigned char *srcData, const int srcDataSize);
  bool YUV422To24(unsigned char *dstData, int dstDataSize,
                  const unsigned char *srcData, const int srcDataSize);
  bool RGBAToRGB24(unsigned char *dstData, int dstDataSize,
                   const unsigned char *srcData, const int srcDataSize);
  bool BGRAToRGB24(unsigned char *dstData, int dstDataSize,
                   const unsigned char *srcData, const int srcDataSize);

  int compressToJPEG(const unsigned char *imageData, const int imageDataSize,
                     unsigned char *&compressedData);
  int compressToHalf(const unsigned char *imageData, const int imageDataSize,
                     unsigned char *&compressedData);
  bool processImageData(const unsigned char *rawData, const int rawDataSize,
                        unsigned char *&outData, int &outDataSize,
                        ImageFormat format, bool compress);
};

typedef std::vector<AudioDevice *> AudioDeviceList;
typedef std::vector<VideoDevice *> VideoDeviceList;

} // namespace pyride

#endif // __cplusplus

#endif // DEVICE_CONTROLLER_H
