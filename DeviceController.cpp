//
//  DeviceController.cpp
//  PyRIDE
//
//  Created by Xun Wang on 14/02/13.
//
//
#include <arpa/inet.h>
#include <pwd.h>
#include <stdlib.h>
#include <sys/types.h>
#include <unistd.h>

#include "DeviceController.h"

namespace pyride {

static const int VideoStreamID = 101;

// a very stupid hack on port count
static int DeviceLocalCount = 0;
static int kSupportedAudioSamplingRate[] = {8000, 12000, 16000, 24000, 48000};
static const int kSupportedAudioSamplingRateSize =
    sizeof(kSupportedAudioSamplingRate) /
    sizeof(kSupportedAudioSamplingRate[0]);

static inline unsigned char clamp(int pixel) {
  if (pixel > 255)
    return 255;
  else if (pixel < 0)
    return 0;

  return pixel;
}

// Human-readable form of an RTP destination key (network-order address and
// host-order data port), for the start/stop diagnostics.
static std::string rtpDestinationString(uint32_t sAddr, unsigned short port) {
  struct in_addr addr;
  addr.s_addr = sAddr;
  char host[INET_ADDRSTRLEN] = {0};
  if (!inet_ntop(AF_INET, &addr, host, sizeof(host))) {
    return std::string("<invalid>") + ":" + std::to_string(port);
  }
  return std::string(host) + ":" + std::to_string(port);
}

DeviceController::DeviceController() {
  isInitialised_ = false;
  devInfo_.deviceID = "";
  devInfo_.deviceName = "";
  devInfo_.deviceLabel = "";
  devInfo_.shouldBeActive = false;
  devInfo_.index = 0;

  clientNo_ = 0;
  isStreaming_ = false;
  packetStamp_ = 0L;
  // this is to prevent a bad crash that occurs when we create a series of
  // RTPSessions with default setting in a quick sucession (on iOS)

  int myport = DeviceLocalCount++ * 2 + 1000 + PYRIDE_VIDEO_STREAM_BASE_PORT;
  // printf( "random port %d\n", myport );
  streamSession_ = new RTPSession(InetHostAddress("0.0.0.0"), myport);
}

DeviceController::~DeviceController() {
  if (streamSession_) {
    delete streamSession_;
    streamSession_ = NULL;
  }
}

void DeviceController::dispatchData(const unsigned char *data,
                                    const int datalength) {
  streamSession_->sendImmediate(packetStamp_++, data, datalength);
  // purge any data received from the clients (they are probably hole puncher)
  const AppDataUnit *adu =
      streamSession_->getData(streamSession_->getFirstTimestamp());
  if (adu) {
    delete adu;
  }
}

bool DeviceController::getUDPSourcePorts(short &dataport, short &ctrlport) {
  dataport = ctrlport = 0;

  if (!streamSession_)
    return false;

  // create UDP sockets
  SOCKET_T controlSocket;
  SOCKET_T dataSocket;
  struct sockaddr_in cAddr;
  struct sockaddr_in dAddr;
  struct sockaddr_in xAddr;

  bool found = false;

  int xLen = sizeof(xAddr);
  int maxFD = 0, localMaxFD;
  fd_set masterFDSet;
  fd_set readyFDSet;

  FD_ZERO(&masterFDSet);
  unsigned char dataBuffer[200];
  unsigned char testData[] = "test";

  if (!streamSession_->addDestination(InetHostAddress("127.0.0.1"),
                                      PYRIDE_CONTROL_PORT)) {
    // ERROR_MSG( "getUDPSourcePorts:: unable to add loop source." );
    return found;
  }
  controlSocket = socket(AF_INET, SOCK_DGRAM, 0);
  if (controlSocket == INVALID_SOCKET) {
    return found;
  }
  dataSocket = socket(AF_INET, SOCK_DGRAM, 0);
  if (dataSocket == INVALID_SOCKET) {
    close(controlSocket);
    return found;
  }

  cAddr.sin_family = AF_INET;
  cAddr.sin_addr.s_addr = INADDR_ANY;
  cAddr.sin_port = htons(PYRIDE_CONTROL_PORT + 1);

  dAddr.sin_family = AF_INET;
  dAddr.sin_addr.s_addr = INADDR_ANY;
  dAddr.sin_port = htons(PYRIDE_CONTROL_PORT);

  if (bind(controlSocket, (struct sockaddr *)&cAddr, sizeof(cAddr)) < 0) {
    close(controlSocket);
    close(dataSocket);
    return found;
  }
  if (bind(dataSocket, (struct sockaddr *)&dAddr, sizeof(dAddr)) < 0) {
    close(controlSocket);
    close(dataSocket);
    return found;
  }

  maxFD = max(maxFD, controlSocket);
  FD_SET(controlSocket, &masterFDSet);
  maxFD = max(maxFD, dataSocket);
  FD_SET(dataSocket, &masterFDSet);

  while (!found) {
    streamSession_->sendImmediate(packetStamp_++, testData, 4);

    FD_ZERO(&readyFDSet);
    memcpy(&readyFDSet, &masterFDSet, sizeof(masterFDSet));
    localMaxFD = maxFD;

    struct timeval timeout;
    timeout.tv_sec = 0;
    timeout.tv_usec = 100000; // 100ms
    select(localMaxFD + 1, &readyFDSet, NULL, NULL, &timeout);

    if (FD_ISSET(controlSocket, &readyFDSet)) {
      (void)recvfrom(controlSocket, dataBuffer, 200, 0, (sockaddr *)&xAddr,
                     (socklen_t *)&xLen);
      dataport = xAddr.sin_port;
    }
    if (FD_ISSET(dataSocket, &readyFDSet)) {
      (void)recvfrom(dataSocket, dataBuffer, 20, 0, (sockaddr *)&xAddr,
                     (socklen_t *)&xLen);
      ctrlport = xAddr.sin_port;
    }
    found = (dataport && ctrlport);
  }
  close(controlSocket);
  close(dataSocket);
  streamSession_->forgetDestination(InetHostAddress("127.0.0.1"),
                                    PYRIDE_CONTROL_PORT);
  // DEBUG_MSG( "Got local source control/data port (%d, %d).", ntohs( dataport
  // ),
  //           ntohs( ctrlport ) );
  return true;
}

bool VideoDevice::YUV422ToRGB24(unsigned char *dstData, int dstDataSize,
                                const unsigned char *srcData,
                                const int srcDataSize) {
  unsigned char *dataPtr = dstData;
  unsigned char *srcDataPtr = (unsigned char *)srcData;
  unsigned char u, v;
  int i;
  int newDataSize = srcDataSize + (srcDataSize >> 1);
  unsigned char *dend = dataPtr + dstDataSize;

  if (newDataSize != dstDataSize) // destination buffer is not what expected
    return false;

  while (dataPtr < dend) {
    u = srcDataPtr[1];
    v = srcDataPtr[3];

    for (i = 0; i < 2; i++) {
      *dataPtr++ = clamp((int)*srcDataPtr + 1.140 * ((int)v - 128));
      *dataPtr++ = clamp((int)*srcDataPtr - 0.396 * ((int)u - 128) -
                         0.581 * ((int)v - 128));
      *dataPtr++ = clamp((int)*srcDataPtr + 2.029 * ((int)u - 128));
      srcDataPtr += 2;
    }
  }
  return true;
}

bool VideoDevice::YUV422To24(unsigned char *dstData, int dstDataSize,
                             const unsigned char *srcData,
                             const int srcDataSize) {
  unsigned char *dataPtr = dstData;
  unsigned char *srcDataPtr = (unsigned char *)srcData;
  // unsigned char y1, y2, u, v;
  // int i;
  int newDataSize = srcDataSize + (srcDataSize >> 1);
  unsigned char *dend = dataPtr + dstDataSize;

  if (newDataSize != dstDataSize) // destination buffer is not what expected
    return false;

  while (dataPtr < dend) {
    /*
     y1 = srcDataPtr[0];
     y2 = srcDataPtr[2];
     u = srcDataPtr[1];
     v = srcDataPtr[3];
     */
    *dataPtr++ = srcDataPtr[0];
    *dataPtr++ = srcDataPtr[1];
    *dataPtr++ = srcDataPtr[3];

    *dataPtr++ = srcDataPtr[2];
    *dataPtr++ = srcDataPtr[1];
    *dataPtr++ = srcDataPtr[3];

    srcDataPtr += 4;
  }
  return true;
}

bool VideoDevice::RGBAToRGB24(unsigned char *dstData, int dstDataSize,
                              const unsigned char *srcData,
                              const int srcDataSize) {
  unsigned char *dataPtr = dstData;
  unsigned char *srcDataPtr = (unsigned char *)srcData;

  int newDataSize = srcDataSize * 3 / 4;
  unsigned char *dend = dataPtr + dstDataSize;

  if (newDataSize != dstDataSize) { // destination buffer is not what expected
    return false;
  }

  while (dataPtr < dend) {
    dataPtr[0] = srcDataPtr[0]; //(*srcDataPtr >> 16) & 0xff;
    dataPtr[1] = srcDataPtr[1]; //(*srcDataPtr >> 8) & 0xff;
    dataPtr[2] = srcDataPtr[2]; //*srcDataPtr & 0xff;

    dataPtr += 3;
    srcDataPtr += 4;
  }
  return true;
}

bool VideoDevice::BGRAToRGB24(unsigned char *dstData, int dstDataSize,
                              const unsigned char *srcData,
                              const int srcDataSize) {
  unsigned char *dataPtr = dstData;
  unsigned char *srcDataPtr = (unsigned char *)srcData;

  int newDataSize = srcDataSize * 3 / 4;
  unsigned char *dend = dataPtr + dstDataSize;

  if (newDataSize != dstDataSize) { // destination buffer is not what expected
    return false;
  }

  while (dataPtr < dend) {
    dataPtr[0] = srcDataPtr[2]; //(*srcDataPtr >> 16) & 0xff;
    dataPtr[1] = srcDataPtr[1]; //(*srcDataPtr >> 8) & 0xff;
    dataPtr[2] = srcDataPtr[0]; //*srcDataPtr & 0xff;

    dataPtr += 3;
    srcDataPtr += 4;
  }
  return true;
}

VideoDevice::VideoDevice()
    : dataHandler_(NULL), outBuffer_(NULL), outBufferSize_(0),
#ifndef JPEG62
      jpegMemBuffer_(NULL), jpegMemBufferSize_(0),
#endif
      imageWidth_(320), imageHeight_(240), imageSize_(320 * 240),
      jpegQuality_(70) {
  vSettings_.fps = 5;
  vSettings_.format = RGB;
  vSettings_.resolution = 1; // 320x240
  vSettings_.reserved = 0;
  this->setProcessParameters();

  streamSession_->setPayloadFormat(DynamicPayloadFormat(VideoStreamID, 90000));

  DualRTPUDPIPv4Channel *dataChan = streamSession_->getDSO();
  SOCKET_T sendSock = dataChan->getSendSocket();

  int optval = 1228800;
  if (setsockopt(sendSock, SOL_SOCKET, SO_SNDBUF, (int *)&optval, sizeof(int)) < 0) {
    ERROR_MSG("Unable to set socket send buffer size.\n");
  }
  // streamSession_->setSessionBandwidth( 100000 );
  streamSession_->startRunning();
  this->getUDPSourcePorts(vSettings_.dataport, vSettings_.ctrlport);
}

VideoDevice::~VideoDevice() {
  if (outBuffer_) { // initialised before
    delete[] outBuffer_;
    outBuffer_ = NULL;
    outBufferSize_ = 0;
  }
#ifdef JPEG62
  jpeg_databuffer_free(&cinfo_);
#else
  if (jpegMemBuffer_) {
    free(jpegMemBuffer_);
    jpegMemBuffer_ = NULL;
    jpegMemBufferSize_ = 0;
  }
#endif
  jpeg_destroy_compress(&cinfo_);
}

void VideoDevice::setProcessParameters() {
  if (vSettings_.resolution >= 0 && vSettings_.resolution < 3) {
    imageWidth_ = kSupportedCameraQuality[(int)vSettings_.resolution].width;
    imageHeight_ = kSupportedCameraQuality[(int)vSettings_.resolution].height;
    imageSize_ = imageWidth_ * imageHeight_;
    if (vSettings_.resolution < 3) {
      jpegQuality_ = kCompressionRate[static_cast<int>(vSettings_.resolution)];
    }
  }

  this->configureImageProcessing();
}

void VideoDevice::setJpegQuality(int quality) {
  if (quality <= 0) {
    return;
  }
  if (quality > 100) {
    quality = 100;
  }
  jpegQuality_ = quality;
  if (outBuffer_) {
    jpeg_set_quality(&cinfo_, jpegQuality_, TRUE);
  }
}

void VideoDevice::resetDestinations() {
  std::lock_guard<std::mutex> lock(destinationsMutex_);
  destinations_.clear();
  clientNo_ = 0;
}

void VideoDevice::setImageSize(int width, int height) {
  if (width <= 0 || height <= 0)
    return;
  if (width == imageWidth_ && height == imageHeight_)
    return;

  imageWidth_ = width;
  imageHeight_ = height;
  imageSize_ = width * height;

  this->configureImageProcessing();

  INFO_MSG("Video frame size is now %dx%d.\n", width, height);
}

void VideoDevice::configureImageProcessing() {
  if (outBuffer_) { // initialised before
    delete[] outBuffer_;
    outBuffer_ = NULL;
    outBufferSize_ = 0;
#ifdef JPEG62
    jpeg_databuffer_free(&cinfo_);
#else
    free(jpegMemBuffer_);
    jpegMemBuffer_ = NULL;
    jpegMemBufferSize_ = 0;
#endif
    jpeg_destroy_compress(&cinfo_);
  }
  outBufferSize_ = imageWidth_ * imageHeight_ * 3;
  outBuffer_ = new unsigned char[outBufferSize_];

  cinfo_.err = jpeg_std_error(&jerr_);
  jpeg_create_compress(&cinfo_);
#ifdef JPEG62
  jpeg_databuffer_dest(&cinfo_);
#else
  // libjpeg may realloc this buffer, so it must use malloc/free ownership,
  // not new[]/delete[].
  jpegMemBufferSize_ = imageWidth_ * imageHeight_ * 3 * 2;
  jpegMemBuffer_ =
      static_cast<unsigned char *>(malloc(jpegMemBufferSize_));
  if (!jpegMemBuffer_) {
    jpegMemBufferSize_ = 0;
  }
#endif

  cinfo_.image_width = imageWidth_;
  cinfo_.image_height = imageHeight_;
  cinfo_.input_components = 3;
  cinfo_.in_color_space = JCS_RGB;
  jpeg_set_defaults(&cinfo_);
  jpeg_set_quality(&cinfo_, jpegQuality_, TRUE);
}

bool VideoDevice::start(struct sockaddr_in &cAddr, unsigned short cDataPort,
                        int lease_seconds) {
  if (!isInitialised_)
    return false;

  const auto key = std::make_pair(
      static_cast<uint32_t>(cAddr.sin_addr.s_addr),
      static_cast<uint16_t>(cDataPort));

  std::lock_guard<std::mutex> lock(destinationsMutex_);

  const auto now = std::chrono::steady_clock::now();

  // A console restart often re-issues start for the same host:port. Do not
  // register a duplicate destination: duplicate entries keep clientNo_ > 1,
  // so the first stop cannot tear the image subscription down. A repeat with
  // a lease is also the heartbeat that keeps a watched stream alive.
  auto existing = destinations_.find(key);
  if (existing != destinations_.end()) {
    if (lease_seconds > 0) {
      existing->second.hasLease = true;
      existing->second.expiresAt = now + std::chrono::seconds(lease_seconds);
    }
    if (!isStreaming_) {
      // Defensive: a previous initWorkerThread() failure can leave the
      // destination registered without a subscription. Retry it instead of
      // reporting a stream that will never produce frames.
      isStreaming_ = true;
      if (!this->initWorkerThread()) {
        isStreaming_ = false;
        return false;
      }
    }
    return true;
  }

  if (!streamSession_->addDestination(InetHostAddress(cAddr.sin_addr),
                                      cDataPort)) {
    return false;
  }
  DestinationLease lease;
  if (lease_seconds > 0) {
    lease.hasLease = true;
    lease.expiresAt = now + std::chrono::seconds(lease_seconds);
  }
  destinations_.emplace(key, lease);
  clientNo_ = static_cast<int>(destinations_.size());
  INFO_MSG("Video device %s: RTP destination %s registered (%d client(s), "
           "lease %s).\n",
           devInfo_.deviceLabel.c_str(),
           rtpDestinationString(key.first, cDataPort).c_str(), clientNo_,
           lease.hasLease ? "yes" : "no");

  if (isStreaming_)
    return true;

  isStreaming_ = true;

  if (!this->initWorkerThread()) {
    // Roll back the destination added above: a failed image subscription must
    // not leave a phantom RTP client (and a duplicate destination on retry).
    if (streamSession_->forgetDestination(InetHostAddress(cAddr.sin_addr),
                                          cDataPort)) {
      destinations_.erase(key);
      isStreaming_ = !destinations_.empty();
    } else {
      // The destination is still registered in ccRTP; keep the state in sync
      // so a later stop can retry forgetDestination().
      isStreaming_ = true;
    }
    clientNo_ = static_cast<int>(destinations_.size());
    return false;
  }

  return true;
}

bool VideoDevice::stop(struct sockaddr_in &cAddr, unsigned short cDataPort) {
  if (!isInitialised_)
    return false;

  const auto key = std::make_pair(
      static_cast<uint32_t>(cAddr.sin_addr.s_addr),
      static_cast<uint16_t>(cDataPort));

  std::lock_guard<std::mutex> lock(destinationsMutex_);

  // Idempotent stop. This is also the defensive cleanup path: if a previous
  // start left a subscription behind while isStreaming_ was cleared, remove
  // it now rather than leaving a DDS reader alive.
  if (!isStreaming_ || destinations_.empty()) {
    destinations_.clear();
    clientNo_ = 0;
    isStreaming_ = false;
    this->finiWorkerThread();
    return true;
  }

  auto it = destinations_.find(key);
  if (it == destinations_.end()) {
    // Not one of this device's destinations; do not tear down other clients.
    WARNING_MSG("Video device %s: stop for unregistered RTP destination %s "
                "ignored (%d other client(s) active).\n",
                devInfo_.deviceLabel.c_str(),
                rtpDestinationString(key.first, cDataPort).c_str(),
                clientNo_);
    return false;
  }

  if (!streamSession_->forgetDestination(InetHostAddress(cAddr.sin_addr),
                                         cDataPort)) {
    return false;
  }

  destinations_.erase(it);
  clientNo_ = static_cast<int>(destinations_.size());
  INFO_MSG("Video device %s: RTP destination %s removed (%d client(s) left).\n",
           devInfo_.deviceLabel.c_str(),
           rtpDestinationString(key.first, cDataPort).c_str(), clientNo_);
  isStreaming_ = !destinations_.empty();
  if (!isStreaming_) {
    this->finiWorkerThread();
  }
  return true;
}

bool VideoDevice::stopAll() {
  if (!isInitialised_)
    return false;

  std::lock_guard<std::mutex> lock(destinationsMutex_);

  // The image subscription is what keeps the camera publisher producing
  // frames, so tear it down even if ccRTP refuses to forget one of the
  // destinations. Without the subscription no further frames are pushed.
  for (const auto &destination : destinations_) {
    struct in_addr addr;
    addr.s_addr = destination.first.first;
    if (!streamSession_->forgetDestination(InetHostAddress(addr),
                                           destination.first.second)) {
      WARNING_MSG("Video device %s: unable to remove RTP destination %s from "
                  "the session; the image subscription is still stopped.\n",
                  devInfo_.deviceLabel.c_str(),
                  rtpDestinationString(destination.first.first,
                                       destination.first.second).c_str());
    } else {
      INFO_MSG("Video device %s: RTP destination %s stopped.\n",
               devInfo_.deviceLabel.c_str(),
               rtpDestinationString(destination.first.first,
                                    destination.first.second).c_str());
    }
  }
  destinations_.clear();
  clientNo_ = 0;
  isStreaming_ = false;
  this->finiWorkerThread();
  return true;
}

void VideoDevice::reapExpiredLeases() {
  const auto now = std::chrono::steady_clock::now();

  std::lock_guard<std::mutex> lock(destinationsMutex_);
  if (destinations_.empty()) {
    return;
  }

  bool removedAny = false;
  for (auto it = destinations_.begin(); it != destinations_.end();) {
    if (!it->second.hasLease || it->second.expiresAt > now) {
      ++it;
      continue;
    }
    struct in_addr addr;
    addr.s_addr = it->first.first;
    const std::string destination =
        rtpDestinationString(it->first.first, it->first.second);
    if (!streamSession_->forgetDestination(InetHostAddress(addr),
                                           it->first.second)) {
      WARNING_MSG("Video device %s: lease expired for RTP destination %s but "
                  "it could not be removed from the session.\n",
                  devInfo_.deviceLabel.c_str(), destination.c_str());
    } else {
      INFO_MSG("Video device %s: lease expired, RTP destination %s removed.\n",
               devInfo_.deviceLabel.c_str(), destination.c_str());
    }
    it = destinations_.erase(it);
    removedAny = true;
  }

  if (!removedAny) {
    return;
  }
  clientNo_ = static_cast<int>(destinations_.size());
  if (destinations_.empty() && isStreaming_) {
    isStreaming_ = false;
    INFO_MSG("Video device %s: no streaming client left after lease expiry; "
             "stopping the image subscription.\n",
             devInfo_.deviceLabel.c_str());
    this->finiWorkerThread();
  }
}

bool VideoDevice::refreshLease(struct sockaddr_in &cAddr,
                               unsigned short cDataPort, int lease_seconds) {
  if (!isInitialised_ || lease_seconds <= 0) {
    return false;
  }

  const auto key = std::make_pair(
      static_cast<uint32_t>(cAddr.sin_addr.s_addr),
      static_cast<uint16_t>(cDataPort));

  std::lock_guard<std::mutex> lock(destinationsMutex_);
  auto it = destinations_.find(key);
  if (it == destinations_.end()) {
    // Removed by a force stop or an expired lease: do not recreate it.
    return false;
  }
  it->second.hasLease = true;
  it->second.expiresAt =
      std::chrono::steady_clock::now() + std::chrono::seconds(lease_seconds);
  return true;
}

std::vector<std::string> VideoDevice::activeDestinations() const {
  std::lock_guard<std::mutex> lock(destinationsMutex_);
  std::vector<std::string> destinations;
  destinations.reserve(destinations_.size());
  for (const auto &destination : destinations_) {
    destinations.push_back(
        rtpDestinationString(destination.first.first, destination.first.second));
  }
  return destinations;
}

void VideoDevice::getVideoSettings(VideoSettings &settings) {
  memcpy((void *)&settings, (void *)&vSettings_, sizeof(VideoSettings));
}

bool VideoDevice::processImageData(const unsigned char *rawData,
                                   const int rawDataSize,
                                   unsigned char *&outData, int &outDataSize,
                                   ImageFormat format, bool compress) {
  unsigned char *myDataPtr = NULL;
  int myDataSize = 0;

  switch (format) {
  case RAW:
    if (vSettings_.format == RAW) {
      if (!YUV422To24(outBuffer_, outBufferSize_, rawData, rawDataSize))
        return false;
      myDataPtr = outBuffer_;
      myDataSize = outBufferSize_;
    } else if (vSettings_.format == RGB) {
      if (!YUV422ToRGB24(outBuffer_, outBufferSize_, rawData, rawDataSize))
        return false;
      myDataPtr = outBuffer_;
      myDataSize = outBufferSize_;
    } else {
      return false;
    }
    break;
  case RGB:
    if (vSettings_.format != RGB) {
      return false;
    }
    myDataPtr = (unsigned char *)rawData;
    myDataSize = rawDataSize;
    break;
  case RGBA:
    if (vSettings_.format == RGB) {
      if (!RGBAToRGB24(outBuffer_, outBufferSize_, rawData, rawDataSize))
        return false;
      myDataPtr = outBuffer_;
      myDataSize = outBufferSize_;
    } else if (vSettings_.format == RGBA || vSettings_.format == PROCESSED) {
      myDataPtr = (unsigned char *)rawData;
      myDataSize = rawDataSize;
    } else {
      return false;
    }
    break;
  case PROCESSED:
    if (vSettings_.format != PROCESSED) {
      return false;
    }
    myDataPtr = (unsigned char *)rawData;
    myDataSize = rawDataSize;
    break;
  default:
    return false;
    break;
  }

  if (compress) {
    if (format == PROCESSED) {
      outDataSize = compressToHalf(myDataPtr, myDataSize, outData);
    } else {
      outDataSize = compressToJPEG(myDataPtr, myDataSize, outData);
    }
  } else {
    outData = myDataPtr;
    outDataSize = myDataSize;
  }
  return (outDataSize > 0);
}

int VideoDevice::compressToJPEG(const unsigned char *imageData,
                                const int imageDataSize,
                                unsigned char *&compressedData) {
  (void)imageDataSize;
  JSAMPROW rowPtr[1];
  unsigned char *data = (unsigned char *)imageData;
#ifdef JPEG62
  int compressedDataSize = 0;
#else
  unsigned long compressedDataSize = (unsigned long)jpegMemBufferSize_;
  jpeg_mem_dest(&cinfo_, &jpegMemBuffer_, &compressedDataSize);
  compressedData = jpegMemBuffer_;
#endif
  jpeg_start_compress(&cinfo_, TRUE);

  int rowStride = imageWidth_ * 3;
  while (cinfo_.next_scanline < (size_t)imageHeight_) {
    /* jpeg_write_scanlines expects an array of pointers to scanlines.
     * Here the array is only one element long, but you could pass
     * more than one scanline at a time if that's more convenient.
     */
    rowPtr[0] = &data[cinfo_.next_scanline * rowStride];
    (void)jpeg_write_scanlines(&cinfo_, rowPtr, 1);
  }

  jpeg_finish_compress(&cinfo_);

#ifdef JPEG62
  compressedData = get_jpeg_data_and_size(&cinfo_, &compressedDataSize);
#endif
  return (int)compressedDataSize;
}

void VideoDevice::processAndSendImageData(const unsigned char *imageData,
                                          const int imageDataSize,
                                          ImageFormat format) {
  int pDataSize = 0;
  unsigned char *pData = NULL;

  if (processImageData(imageData, imageDataSize, pData, pDataSize, format,
                       true)) {
    this->dispatchData(pData, pDataSize);
    // printf( "dispatch size %d\n", pDataSize );
  }
}

void VideoDevice::saveToJPEG(const unsigned char *imageData,
                             const int imageDataSize, ImageFormat format) {
  int pDataSize = 0;
  unsigned char *pData = NULL;

  if (!processImageData(imageData, imageDataSize, pData, pDataSize, format,
                        false)) {
    return;
  }
  // save to file
  FILE *outfile = NULL;
  char filename[200];

  struct timeval now;
  gettimeofday(&now, NULL);
  struct tm *lt = localtime(&(now.tv_sec));

  char *homedir = getenv("HOME");
  if (!homedir) {
    struct passwd *pw = getpwuid(getuid());
    if (!pw) {
      ERROR_MSG("Unable to determine home directory.\n");
      return;
    }
    homedir = pw->pw_dir;
  }

  snprintf(filename, sizeof(filename), "%s/%s/%s_snapshot_%02d%02d%02d_%02d%02d%02d.jpg", homedir,
           PYRIDE_SNAPSHOT_SAVE_DIRECTORY, devInfo_.deviceLabel.c_str(),
           1900 + lt->tm_year, lt->tm_mon + 1, lt->tm_mday, lt->tm_hour,
           lt->tm_min, lt->tm_sec);

  if ((outfile = fopen(filename, "wb")) == NULL) {
    ERROR_MSG("Unable to save a snapshot at %s!\n", filename);
    return;
  }
  // DO a second compression
  struct jpeg_compress_struct cinfo;
  struct jpeg_error_mgr jerr;

  cinfo.err = jpeg_std_error(&jerr);
  jpeg_create_compress(&cinfo);
  cinfo.image_width = imageWidth_;
  cinfo.image_height = imageHeight_;
  cinfo.input_components = 3;
  cinfo.in_color_space = cinfo_.in_color_space;
  jpeg_set_defaults(&cinfo);
  jpeg_set_quality(&cinfo, 70, TRUE);
  jpeg_stdio_dest(&cinfo, outfile);

  JSAMPROW rowPtr[1];
  unsigned char *data = pData;

  jpeg_start_compress(&cinfo, TRUE);

  int rowStride = imageWidth_ * 3;
  while (cinfo.next_scanline < (size_t)imageHeight_) {
    /* jpeg_write_scanlines expects an array of pointers to scanlines.
     * Here the array is only one element long, but you could pass
     * more than one scanline at a time if that's more convenient.
     */
    rowPtr[0] = &data[cinfo.next_scanline * rowStride];
    (void)jpeg_write_scanlines(&cinfo, rowPtr, 1);
  }

  jpeg_finish_compress(&cinfo);
  fclose(outfile);
  jpeg_destroy_compress(&cinfo);

  if (dataHandler_) {
    dataHandler_->onSnapshotImage(string(filename));
    dataHandler_ = NULL;
  }
}

int VideoDevice::compressToHalf(const unsigned char *imageData,
                                const int imageDataSize,
                                unsigned char *&compressedData) {
  if (imageDataSize != imageSize_)
    return 0;

  int halfSize = imageSize_ >> 1;

  unsigned char *imageDataPtr = (unsigned char *)imageData;

  for (int i = 0; i < halfSize; i++) {
    outBuffer_[i] = imageDataPtr[0] << 4 | (imageDataPtr[1] & 0xf);
    imageDataPtr += 2;
  }

  compressedData = outBuffer_;

  return halfSize;
}

AudioDevice::AudioDevice() : audioEncoder_(NULL), encodedAudio_(NULL) {
  aSettings_.channels = 1;
  aSettings_.sampling = PYRIDE_AUDIO_SAMPLE_RATE;
  aSettings_.samplebytes = 2;

  if (this->setProcessParameters()) {
    streamSession_->setPayloadFormat(StaticPayloadFormat(sptPCMU));
    streamSession_->startRunning();
    this->getUDPSourcePorts(aSettings_.dataport, aSettings_.ctrlport);
  } else {
    ERROR_MSG("Unable to create audio streaming device\n");
  }
}

AudioDevice::~AudioDevice() {
  if (encodedAudio_) {
    delete[] encodedAudio_;
    encodedAudio_ = NULL;
  }

  if (audioEncoder_) {
    opus_encoder_destroy(audioEncoder_);
    audioEncoder_ = NULL;
  }
}

bool AudioDevice::setProcessParameters() {
  if (audioEncoder_) {
    opus_encoder_destroy(audioEncoder_);
    audioEncoder_ = NULL;
  }

  bool supported = false;
  for (int i = 0; i < kSupportedAudioSamplingRateSize; i++) {
    if (aSettings_.sampling == kSupportedAudioSamplingRate[i]) {
      supported = true;
      break;
    }
  }

  if (supported && aSettings_.channels < 3) {
    int err = 0;
    audioEncoder_ = opus_encoder_create(
        aSettings_.sampling, aSettings_.channels, OPUS_APPLICATION_VOIP, &err);

    if (audioEncoder_ && err == OPUS_OK) {
      audioFrameSize_ = PYRIDE_AUDIO_FRAME_PERIOD * aSettings_.sampling;
      // max output buffer == auto opus bitrate == 8 * 1 second data
      maxEncodedDataSize_ =
          int(1 / PYRIDE_AUDIO_FRAME_PERIOD) * 60 + aSettings_.sampling;

      if (encodedAudio_) {
        delete[] encodedAudio_;
      }
      encodedAudio_ = new unsigned char[maxEncodedDataSize_];
      return true;
    }
  }
  ERROR_MSG("Unable to initialise Opus audio encoder, check sampling rate and "
            "channels.\n");
  return false;
}

bool AudioDevice::start(struct sockaddr_in &cAddr, unsigned short cDataPort) {
  if (!isInitialised_)
    return false;

  // A second client for an already-streaming device is a successful no-op.
  if (isStreaming_)
    return true;

  if (!streamSession_->addDestination(InetHostAddress(cAddr.sin_addr),
                                     cDataPort))
    return false;

  clientNo_ = 1;
  isStreaming_ = true;

  if (!this->initWorkerThread()) {
    // Roll back the destination added above; otherwise a failed subscriber
    // leaves a phantom RTP client and a duplicate destination on retry.
    streamSession_->forgetDestination(InetHostAddress(cAddr.sin_addr), cDataPort);
    clientNo_ = 0;
    isStreaming_ = false;
    return false;
  }

  return true;
}

bool AudioDevice::stop(struct sockaddr_in &cAddr, unsigned short cDataPort) {
  bool retVal = false;

  if (!isInitialised_ || !isStreaming_)
    return retVal;

  if (streamSession_->forgetDestination(InetHostAddress(cAddr.sin_addr),
                                        cDataPort)) {
    clientNo_--;
    retVal = true;
  }

  isStreaming_ = (clientNo_ > 0);

  if (!isStreaming_) {
    this->finiWorkerThread();
  }
  return retVal;
}

void AudioDevice::getAudioSettings(AudioSettings &settings) {
  memcpy((void *)&settings, (void *)&aSettings_, sizeof(AudioSettings));
}

void AudioDevice::processAndSendAudioData(const signed short *data,
                                          const int nofSamples) {
  if (!audioEncoder_)
    return;

  int dataFrames = nofSamples / audioFrameSize_;

  if (dataFrames > int(1 / PYRIDE_AUDIO_FRAME_PERIOD)) {
    WARNING_MSG("Input audio sample frames is too big\n");
    dataFrames = int(1 / PYRIDE_AUDIO_FRAME_PERIOD);
  }
  signed short *audioDataPtr = (short *)data;
  unsigned char *encodedDataPtr = encodedAudio_;

  int elen = 0;

  if (dataFrames > 0) {
    for (int i = 0; i < dataFrames; i++) {
      elen = opus_encode(audioEncoder_, audioDataPtr, audioFrameSize_,
                         encodedDataPtr, maxEncodedDataSize_);
      if (elen > 0) {
        encodedDataPtr += elen;
        audioDataPtr += audioFrameSize_ * aSettings_.channels;
      } else {
        ERROR_MSG("opus encoding error %d\n", elen);
      }
    };
    this->dispatchData(encodedAudio_, encodedDataPtr - encodedAudio_);
  }
}

} // namespace pyride
