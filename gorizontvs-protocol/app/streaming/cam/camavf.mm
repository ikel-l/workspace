#include "camavf.h"

#include "camfeed.h"

#include <SDL.h>

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

// This file is built without ARC, as the rest of the program

// Takes the pictures from the system, on the queue the output was given
@interface GvsCamReceiver : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
{
    CamFeed* _feed;
}
- (instancetype)initWithFeed:(CamFeed*)feed;
- (void)cameraFailed:(NSNotification*)notification;
@end

@implementation GvsCamReceiver

- (instancetype)initWithFeed:(CamFeed*)feed
{
    self = [super init];
    if (self != nil) {
        _feed = feed;
    }
    return self;
}

- (void)captureOutput:(AVCaptureOutput*)output
didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
       fromConnection:(AVCaptureConnection*)connection
{
    (void)output;
    (void)connection;

    CVImageBufferRef image = CMSampleBufferGetImageBuffer(sampleBuffer);
    if (image == NULL) {
        return;
    }
    OSType kind = CVPixelBufferGetPixelFormatType(image);
    if (kind != kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange &&
            kind != kCVPixelFormatType_420YpCbCr8BiPlanarFullRange) {
        return;
    }
    if (CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
        return;
    }
    if (CVPixelBufferGetPlaneCount(image) >= 2) {
        _feed->nv12((const uint8_t*)CVPixelBufferGetBaseAddressOfPlane(image, 0),
                    (int)CVPixelBufferGetBytesPerRowOfPlane(image, 0),
                    (const uint8_t*)CVPixelBufferGetBaseAddressOfPlane(image, 1),
                    (int)CVPixelBufferGetBytesPerRowOfPlane(image, 1),
                    (int)CVPixelBufferGetWidth(image), (int)CVPixelBufferGetHeight(image),
                    kind == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange, SDL_GetTicks());
    }
    CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
}

- (void)cameraFailed:(NSNotification*)notification
{
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                 "Camera: macOS gives no more pictures: %s",
                 [[notification name] UTF8String]);
    _feed->fail();
}

@end

struct CamAvf::Private
{
    CamFeed feed;
    AVCaptureSession* session = nil;
    AVCaptureDevice* device = nil;
    AVCaptureVideoDataOutput* output = nil;
    GvsCamReceiver* receiver = nil;
    dispatch_queue_t queue = NULL;
};

namespace {

std::string text(NSString* string)
{
    const char* bytes = string != nil ? [string UTF8String] : NULL;
    return bytes != NULL ? std::string(bytes) : std::string();
}

std::string lower(std::string value)
{
    for (char& one : value) {
        if (one >= 'A' && one <= 'Z') {
            one = (char)(one - 'A' + 'a');
        }
    }
    return value;
}

// May this program have the camera: the user is asked when the system does not know yet
bool allowed(std::string* error)
{
    AVAuthorizationStatus status = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo];
    if (status == AVAuthorizationStatusNotDetermined) {
        dispatch_semaphore_t answered = dispatch_semaphore_create(0);
        [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL granted) {
            (void)granted;
            dispatch_semaphore_signal(answered);
        }];
        // The question stays on the screen until it is answered; this is not waited for longer
        dispatch_semaphore_wait(answered, dispatch_time(DISPATCH_TIME_NOW, (int64_t)60 * NSEC_PER_SEC));
        dispatch_release(answered);
        status = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo];
    }
    if (status == AVAuthorizationStatusAuthorized) {
        return true;
    }
    if (status == AVAuthorizationStatusNotDetermined) {
        *error = "the question of macOS whether this program may have the camera is not answered";
    } else {
        *error = "macOS does not let this program have the camera: System Settings, Privacy & Security, Camera";
    }
    return false;
}

// The cameras there are, the usual one first
NSArray<AVCaptureDevice*>* cameras()
{
    NSMutableArray<AVCaptureDevice*>* all = [NSMutableArray array];
    AVCaptureDevice* usual = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
    if (usual != nil) {
        [all addObject:usual];
    }

    NSMutableArray<AVCaptureDeviceType>* kinds = [NSMutableArray arrayWithObject:AVCaptureDeviceTypeBuiltInWideAngleCamera];
#if defined(__MAC_14_0) && __MAC_OS_X_VERSION_MAX_ALLOWED >= __MAC_14_0
    if (@available(macOS 14.0, *)) {
        [kinds addObject:AVCaptureDeviceTypeExternal];
    } else
#endif
    {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        [kinds addObject:AVCaptureDeviceTypeExternalUnknown];
#pragma clang diagnostic pop
    }
    AVCaptureDeviceDiscoverySession* search =
            [AVCaptureDeviceDiscoverySession discoverySessionWithDeviceTypes:kinds
                                                                   mediaType:AVMediaTypeVideo
                                                                    position:AVCaptureDevicePositionUnspecified];
    for (AVCaptureDevice* one in [search devices]) {
        if (![all containsObject:one]) {
            [all addObject:one];
        }
    }
    return all;
}

}

CamAvf::CamAvf()
    : m_Private(new Private())
{
}

CamAvf::~CamAvf()
{
    close();
    delete m_Private;
}

bool CamAvf::open(const CamLimits& limits, int* fps, std::string* error)
{
    close();

    @autoreleasepool {
        if (!allowed(error)) {
            return false;
        }

        const char* named = getenv("GORIZONTVS_CAM_DEVICE");
        std::string part = named != NULL ? lower(named) : std::string();
        NSArray<AVCaptureDevice*>* all = cameras();
        std::string why = [all count] == 0 ? "this computer has no camera" :
                                              "no camera has '" + part + "' in its name (GORIZONTVS_CAM_DEVICE)";

        for (AVCaptureDevice* device in all) {
            std::string name = text([device localizedName]);
            if (!part.empty() && lower(name).find(part) == std::string::npos) {
                continue;
            }

            // What the camera can give
            NSArray<AVCaptureDeviceFormat*>* formats = [device formats];
            std::vector<CamMode> modes;
            for (NSUInteger index = 0; index < [formats count]; index++) {
                AVCaptureDeviceFormat* format = [formats objectAtIndex:index];
                CMVideoDimensions size = CMVideoFormatDescriptionGetDimensions([format formatDescription]);
                double most = 0;
                for (AVFrameRateRange* range in [format videoSupportedFrameRateRanges]) {
                    if ([range maxFrameRate] > most) {
                        most = [range maxFrameRate];
                    }
                }
                CamMode mode;
                mode.width = size.width;
                mode.height = size.height;
                mode.fps = (int)(most + 0.5);
                mode.index = (int)index;
                modes.push_back(mode);
            }
            modes = CamModes::sorted(modes, limits);
            if (modes.empty()) {
                why = name + ": the camera names no pictures it can give";
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Camera: passed over: %s", why.c_str());
                continue;
            }
            CamMode mode = modes.front();
            AVCaptureDeviceFormat* format = [formats objectAtIndex:(NSUInteger)mode.index];
            int wanted = CamModes::wantedFps(mode, limits);

            NSError* failure = nil;
            AVCaptureDeviceInput* input = [AVCaptureDeviceInput deviceInputWithDevice:device error:&failure];
            if (input == nil) {
                why = name + ": the camera cannot be taken: " + text([failure localizedDescription]);
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Camera: passed over: %s", why.c_str());
                continue;
            }

            AVCaptureSession* session = [[AVCaptureSession alloc] init];
            AVCaptureVideoDataOutput* output = [[AVCaptureVideoDataOutput alloc] init];
            [output setVideoSettings:@{
                (NSString*)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
            }];
            [output setAlwaysDiscardsLateVideoFrames:YES];

            if (![session canAddInput:input] || ![session canAddOutput:output]) {
                why = name + ": the camera cannot be read";
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Camera: passed over: %s", why.c_str());
                [output release];
                [session release];
                continue;
            }

            Private& own = *m_Private;
            own.feed.start(limits);
            own.receiver = [[GvsCamReceiver alloc] initWithFeed:&own.feed];
            own.queue = dispatch_queue_create("ru.gorizontvs.camera", DISPATCH_QUEUE_SERIAL);
            [output setSampleBufferDelegate:own.receiver queue:own.queue];

            [session beginConfiguration];
            [session addInput:input];
            [session addOutput:output];
            [session commitConfiguration];

            // The size and the rate are kept by the camera while it is held like this, and
            // the session does not choose its own
            bool held = [device lockForConfiguration:&failure];
            if (held) {
                @try {
                    [device setActiveFormat:format];
                    for (AVFrameRateRange* range in [format videoSupportedFrameRateRanges]) {
                        if (wanted >= [range minFrameRate] - 0.5 && wanted <= [range maxFrameRate] + 0.5) {
                            // As the camera names it when it is its fastest: a time made here
                            // may differ by a rounding and is refused then
                            CMTime every = wanted >= [range maxFrameRate] - 0.5 ? [range minFrameDuration] : CMTimeMake(1, wanted);
                            [device setActiveVideoMinFrameDuration:every];
                            [device setActiveVideoMaxFrameDuration:every];
                            break;
                        }
                    }
                } @catch (NSException* refused) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Camera: %s does not take %dx%d at %d frames in a second, it gives what it chooses: %s",
                                name.c_str(), mode.width, mode.height, wanted, text([refused reason]).c_str());
                }
            } else {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Camera: %s cannot be told what pictures to give, it gives what it chooses: %s",
                            name.c_str(), text([failure localizedDescription]).c_str());
            }

            NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
            [center addObserver:own.receiver selector:@selector(cameraFailed:)
                           name:AVCaptureSessionRuntimeErrorNotification object:session];
            [center addObserver:own.receiver selector:@selector(cameraFailed:)
                           name:AVCaptureDeviceWasDisconnectedNotification object:device];

            [session startRunning];
            if (held) {
                [device unlockForConfiguration];
            }

            own.session = session;
            own.output = output;
            own.device = [device retain];

            if (![session isRunning]) {
                why = name + ": the camera does not start";
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Camera: passed over: %s", why.c_str());
                close();
                continue;
            }

            m_Name = name;
            m_Mode = mode;
            *fps = wanted;
            return true;
        }

        *error = why;
        return false;
    }
}

int CamAvf::read(CamFrame* frame, int timeoutMs)
{
    return m_Private->feed.take(frame, timeoutMs);
}

void CamAvf::close()
{
    Private& own = *m_Private;
    // What the system still gives is dropped from now on
    own.feed.stop();

    @autoreleasepool {
        if (own.receiver != nil) {
            [[NSNotificationCenter defaultCenter] removeObserver:own.receiver];
        }
        if (own.session != nil) {
            // The camera is free for the other programs after it
            [own.session stopRunning];
        }
        if (own.output != nil) {
            [own.output setSampleBufferDelegate:nil queue:NULL];
        }
        if (own.queue != NULL) {
            // Whatever is being given at this moment is over after it
            dispatch_sync(own.queue, ^{
            });
            dispatch_release(own.queue);
            own.queue = NULL;
        }
        [own.output release];
        own.output = nil;
        [own.session release];
        own.session = nil;
        [own.device release];
        own.device = nil;
        [own.receiver release];
        own.receiver = nil;
    }
}

std::string CamAvf::description() const
{
    char size[64];
    snprintf(size, sizeof(size), ", %dx%d, %d frames in a second", m_Mode.width, m_Mode.height, m_Mode.fps);
    return (m_Name.empty() ? std::string("a camera") : m_Name) + size;
}
