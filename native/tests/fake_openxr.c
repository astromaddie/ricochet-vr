/*
A stand-in for libopenxr_loader.so.1, to run the VR build on a PC without a headset. It hands out GL
textures as swapchain images, reports eyes with off-centre fields of view like the Frame's, and plays
the hands and buttons from a script. Nothing it says about frame times means anything.

  gcc -shared -fPIC -I3rdparty/xash3d-fwgs/3rdparty/openxr/include native/tests/fake_openxr.c \
    -o libopenxr_loader.so.1 -Wl,-soname,libopenxr_loader.so.1 -lGL -lX11 -lm

FAKE_XR_SCRIPT names a file with a line for each change, times in seconds from the first frame:

  2.0 right 0.2 1.3 -0.4 10 -5      a hand's place in metres and its yaw and pitch in degrees (or head)
  2.5 trigger_right 1               buttons: trigger_, grip_, stick_, a, b, x, y, menu
  3.0 move 0 1                      the sticks: move and turn

Places are blended between lines, and buttons switch at theirs.
*/
#define XR_USE_PLATFORM_XLIB
#define XR_USE_GRAPHICS_API_OPENGL
#include <GL/gl.h>
#include <GL/glx.h>
#include <X11/Xlib.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#define EXPORT __attribute__((visibility("default")))
#define HZ 72
#define ARRAY(a) (sizeof(a) / sizeof((a)[0]))

enum { HEAD, LEFT, RIGHT, MOVE, TURN, TRIGGER_L, TRIGGER_R, GRIP_L, GRIP_R, STICK_L, STICK_R, A, B, X, Y, MENU, TRACKS };
static const char *track_names[TRACKS] = { "head", "left", "right", "move", "turn", "trigger_left", "trigger_right",
	"grip_left", "grip_right", "stick_left", "stick_right", "a", "b", "x", "y", "menu" };
typedef struct { double time; float v[5]; } keyframe;
static struct { keyframe keys[512]; int count; } tracks[TRACKS];
static double start = -1;

static double Now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec * 1e-9;
}

static void AddKey(int track, double time, float a, float b, float c, float d, float e)
{
	if (tracks[track].count < (int)ARRAY(tracks[0].keys))
		tracks[track].keys[tracks[track].count++] = (keyframe){ time, { a, b, c, d, e } };
}

static void ReadScript(void)
{
	const char *path = getenv("FAKE_XR_SCRIPT");
	FILE *f = path ? fopen(path, "r") : NULL;
	char line[256], name[32];

	AddKey(HEAD, 0, 0, 1.65f, 0, 0, 0);
	AddKey(LEFT, 0, -0.2f, 1.25f, -0.35f, 0, 0);
	AddKey(RIGHT, 0, 0.2f, 1.3f, -0.4f, 0, 0);
	while (f && fgets(line, sizeof(line), f))
	{
		double time;
		float v[5] = { 0 };
		if (line[0] == '#' || sscanf(line, "%lf %31s %f %f %f %f %f", &time, name, v, v + 1, v + 2, v + 3, v + 4) < 3) continue;
		for (int i = 0; i < TRACKS; i++)
			if (!strcmp(name, track_names[i])) AddKey(i, time, v[0], v[1], v[2], v[3], v[4]);
	}
	if (f) fclose(f);
}

static void Track(int track, float *out)
{
	const double now = start < 0 ? 0 : Now() - start;
	const int count = tracks[track].count;
	int i = 0;

	memset(out, 0, sizeof(float) * 5);
	if (!count || now < tracks[track].keys[0].time) return;
	while (i + 1 < count && tracks[track].keys[i + 1].time <= now) i++;
	const keyframe *a = &tracks[track].keys[i];
	memcpy(out, a->v, sizeof(a->v));
	if (track <= RIGHT && i + 1 < count && now > a->time)
	{
		const keyframe *b = a + 1;
		const float t = (now - a->time) / (b->time - a->time);
		for (int j = 0; j < 5; j++) out[j] += (b->v[j] - a->v[j]) * t;
	}
}

static XrQuaternionf Mul(XrQuaternionf a, XrQuaternionf b)
{
	return (XrQuaternionf){ a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
		a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
static XrQuaternionf Conj(XrQuaternionf q) { return (XrQuaternionf){ -q.x, -q.y, -q.z, q.w }; }
static XrVector3f Rotate(XrQuaternionf q, XrVector3f v)
{
	const XrQuaternionf r = Mul(Mul(q, (XrQuaternionf){ v.x, v.y, v.z, 0 }), Conj(q));
	return (XrVector3f){ r.x, r.y, r.z };
}
static XrPosef Compose(XrPosef a, XrPosef b)
{
	const XrVector3f p = Rotate(a.orientation, b.position);
	return (XrPosef){ Mul(a.orientation, b.orientation), { a.position.x + p.x, a.position.y + p.y, a.position.z + p.z } };
}
static XrPosef Inverse(XrPosef a)
{
	const XrQuaternionf q = Conj(a.orientation);
	const XrVector3f p = Rotate(q, a.position);
	return (XrPosef){ q, { -p.x, -p.y, -p.z } };
}
static XrPosef TrackPose(int track)
{
	float v[5];
	Track(track, v);
	const float yaw = v[3] * M_PI / 360, pitch = v[4] * M_PI / 360;
	return (XrPosef){ Mul((XrQuaternionf){ 0, sinf(yaw), 0, cosf(yaw) }, (XrQuaternionf){ sinf(pitch), 0, 0, cosf(pitch) }),
		{ v[0], v[1], v[2] } };
}

/* spaces, actions and paths */
typedef struct { int track; XrPosef offset; } space_t; /* track -1: fixed in the room */
typedef struct { char name[64]; } named_action;
static char paths[256][XR_MAX_PATH_LENGTH];
static int path_count;

static XrPosef SpacePose(XrSpace s)
{
	const space_t *space = (const space_t *)s;
	return space->track < 0 ? space->offset : Compose(TrackPose(space->track), space->offset);
}

EXPORT XrResult XRAPI_CALL xrStringToPath(XrInstance i, const char *s, XrPath *out)
{
	for (int n = 0; n < path_count; n++) if (!strcmp(paths[n], s)) { *out = n + 1; return XR_SUCCESS; }
	strncpy(paths[path_count], s, XR_MAX_PATH_LENGTH - 1);
	*out = ++path_count;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrPathToString(XrInstance i, XrPath p, uint32_t cap, uint32_t *n, char *out)
{
	*n = strlen(paths[p - 1]) + 1;
	if (cap) snprintf(out, cap, "%s", paths[p - 1]);
	return XR_SUCCESS;
}

/* instance and system */
static const char *extensions[] = { "XR_KHR_opengl_enable", "XR_FB_display_refresh_rate" };
EXPORT XrResult XRAPI_CALL xrEnumerateInstanceExtensionProperties(const char *l, uint32_t cap, uint32_t *n, XrExtensionProperties *p)
{
	*n = ARRAY(extensions);
	for (uint32_t i = 0; p && i < cap && i < *n; i++) { strcpy(p[i].extensionName, extensions[i]); p[i].extensionVersion = 1; }
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrCreateInstance(const XrInstanceCreateInfo *info, XrInstance *out)
{
	ReadScript();
	fprintf(stderr, "[fake xr] instance for \"%s\"\n", info->applicationInfo.applicationName);
	*out = (XrInstance)1;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrDestroyInstance(XrInstance i) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrGetInstanceProperties(XrInstance i, XrInstanceProperties *p)
{
	strcpy(p->runtimeName, "fake");
	p->runtimeVersion = 1;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrResultToString(XrInstance i, XrResult r, char *out) { snprintf(out, XR_MAX_RESULT_STRING_SIZE, "%d", r); return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrGetSystem(XrInstance i, const XrSystemGetInfo *info, XrSystemId *out) { *out = 1; return XR_SUCCESS; }

static XrResult XRAPI_CALL Requirements(XrInstance i, XrSystemId s, XrGraphicsRequirementsOpenGLKHR *r)
{
	r->minApiVersionSupported = XR_MAKE_VERSION(3, 0, 0);
	r->maxApiVersionSupported = XR_MAKE_VERSION(5, 0, 0);
	return XR_SUCCESS;
}
static XrResult XRAPI_CALL Rates(XrSession s, uint32_t cap, uint32_t *n, float *r) { *n = 1; if (cap) r[0] = HZ; return XR_SUCCESS; }
static XrResult XRAPI_CALL Rate(XrSession s, float *r) { *r = HZ; return XR_SUCCESS; }
static XrResult XRAPI_CALL SetRate(XrSession s, float r) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrGetInstanceProcAddr(XrInstance i, const char *name, PFN_xrVoidFunction *out)
{
	*out = !strcmp(name, "xrGetOpenGLGraphicsRequirementsKHR") ? (PFN_xrVoidFunction)Requirements :
		!strcmp(name, "xrEnumerateDisplayRefreshRatesFB") ? (PFN_xrVoidFunction)Rates :
		!strcmp(name, "xrGetDisplayRefreshRateFB") ? (PFN_xrVoidFunction)Rate :
		!strcmp(name, "xrRequestDisplayRefreshRateFB") ? (PFN_xrVoidFunction)SetRate : NULL;
	return *out ? XR_SUCCESS : XR_ERROR_FUNCTION_UNSUPPORTED;
}

/* session */
static const XrSessionState states[] = { XR_SESSION_STATE_IDLE, XR_SESSION_STATE_READY, XR_SESSION_STATE_SYNCHRONIZED,
	XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_FOCUSED };
static int next_state = -1;
static double next_frame;

EXPORT XrResult XRAPI_CALL xrCreateSession(XrInstance i, const XrSessionCreateInfo *info, XrSession *out)
{
	next_state = 0;
	*out = (XrSession)1;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrDestroySession(XrSession s) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrBeginSession(XrSession s, const XrSessionBeginInfo *i) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrEndSession(XrSession s) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrPollEvent(XrInstance i, XrEventDataBuffer *b)
{
	if (next_state < 0 || next_state >= (int)ARRAY(states)) return XR_EVENT_UNAVAILABLE;
	XrEventDataSessionStateChanged *e = (XrEventDataSessionStateChanged *)b;
	e->type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED;
	e->session = (XrSession)1;
	e->state = states[next_state++];
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrWaitFrame(XrSession s, const XrFrameWaitInfo *i, XrFrameState *f)
{
	const double now = Now();
	if (start < 0) start = now;
	if (next_frame > now) usleep((next_frame - now) * 1e6);
	next_frame = fmax(next_frame, now) + 1.0 / HZ;
	f->predictedDisplayTime = (XrTime)(next_frame * 1e9);
	f->predictedDisplayPeriod = 1000000000 / HZ;
	f->shouldRender = XR_TRUE;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrBeginFrame(XrSession s, const XrFrameBeginInfo *i) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrEndFrame(XrSession s, const XrFrameEndInfo *i) { return XR_SUCCESS; }

/* views */
static const XrFovf fovs[2] = { { -0.942478f, 0.733038f, 0.802851f, -0.907571f }, { -0.733038f, 0.942478f, 0.802851f, -0.907571f } };
EXPORT XrResult XRAPI_CALL xrEnumerateViewConfigurations(XrInstance i, XrSystemId s, uint32_t cap, uint32_t *n, XrViewConfigurationType *t)
{
	*n = 1;
	if (cap) t[0] = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrGetViewConfigurationProperties(XrInstance i, XrSystemId s, XrViewConfigurationType t, XrViewConfigurationProperties *p)
{
	p->viewConfigurationType = t;
	p->fovMutable = XR_FALSE;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrEnumerateViewConfigurationViews(XrInstance i, XrSystemId s, XrViewConfigurationType t, uint32_t cap, uint32_t *n, XrViewConfigurationView *v)
{
	*n = 2;
	for (uint32_t e = 0; e < cap && e < 2; e++)
	{
		v[e].recommendedImageRectWidth = v[e].recommendedImageRectHeight = 1728;
		v[e].maxImageRectWidth = v[e].maxImageRectHeight = 8192;
		v[e].recommendedSwapchainSampleCount = v[e].maxSwapchainSampleCount = 1;
	}
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrLocateViews(XrSession s, const XrViewLocateInfo *info, XrViewState *state, uint32_t cap, uint32_t *n, XrView *v)
{
	const XrPosef head = Compose(Inverse(SpacePose(info->space)), TrackPose(HEAD));
	state->viewStateFlags = 15;
	*n = 2;
	for (uint32_t e = 0; e < cap && e < 2; e++)
	{
		v[e].pose = Compose(head, (XrPosef){ { 0, 0, 0, 1 }, { e ? 0.0315f : -0.0315f, 0, 0 } });
		v[e].fov = fovs[e];
	}
	return XR_SUCCESS;
}

/* spaces */
EXPORT XrResult XRAPI_CALL xrEnumerateReferenceSpaces(XrSession s, uint32_t cap, uint32_t *n, XrReferenceSpaceType *t)
{
	*n = 3;
	if (cap >= 3) { t[0] = XR_REFERENCE_SPACE_TYPE_VIEW; t[1] = XR_REFERENCE_SPACE_TYPE_LOCAL; t[2] = XR_REFERENCE_SPACE_TYPE_STAGE; }
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrGetReferenceSpaceBoundsRect(XrSession s, XrReferenceSpaceType t, XrExtent2Df *b) { b->width = b->height = 2; return XR_SUCCESS; }
static XrSpace MakeSpace(int track, XrPosef offset)
{
	space_t *space = calloc(1, sizeof(*space));
	space->track = track;
	space->offset = offset;
	return (XrSpace)space;
}
EXPORT XrResult XRAPI_CALL xrCreateReferenceSpace(XrSession s, const XrReferenceSpaceCreateInfo *i, XrSpace *out)
{
	XrPosef offset = i->poseInReferenceSpace;
	if (i->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) offset.position.y += 1.65f;
	*out = MakeSpace(i->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_VIEW ? HEAD : -1, offset);
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrCreateActionSpace(XrSession s, const XrActionSpaceCreateInfo *i, XrSpace *out)
{
	*out = MakeSpace(strstr(((named_action *)i->action)->name, "left") ? LEFT : RIGHT, i->poseInActionSpace);
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrDestroySpace(XrSpace s) { free((void *)s); return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrLocateSpace(XrSpace s, XrSpace base, XrTime t, XrSpaceLocation *l)
{
	l->pose = Compose(Inverse(SpacePose(base)), SpacePose(s));
	l->locationFlags = 15;
	/* FAKE_XR_ASLEEP=1: no controller has woken up, so there's no pose for the hands */
	const int track = ((const space_t *)s)->track;
	if (track >= 0 && track != HEAD && getenv("FAKE_XR_ASLEEP"))
	{
		memset(&l->pose, 0, sizeof(l->pose));
		l->locationFlags = 0;
	}
	return XR_SUCCESS;
}

/* swapchains */
typedef struct { GLuint images[3]; int next; } swapchain_t;
EXPORT XrResult XRAPI_CALL xrEnumerateSwapchainFormats(XrSession s, uint32_t cap, uint32_t *n, int64_t *f)
{
	*n = 2;
	if (cap >= 2) { f[0] = 0x8C43; f[1] = GL_RGBA8; } /* sRGB8_ALPHA8 */
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrCreateSwapchain(XrSession s, const XrSwapchainCreateInfo *i, XrSwapchain *out)
{
	swapchain_t *chain = calloc(1, sizeof(*chain));
	GLint bound;
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
	glGenTextures(3, chain->images);
	for (int n = 0; n < 3; n++)
	{
		glBindTexture(GL_TEXTURE_2D, chain->images[n]);
		glTexImage2D(GL_TEXTURE_2D, 0, (GLint)i->format, i->width, i->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	}
	glBindTexture(GL_TEXTURE_2D, bound);
	*out = (XrSwapchain)chain;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrDestroySwapchain(XrSwapchain c) { glDeleteTextures(3, ((swapchain_t *)c)->images); free((void *)c); return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrEnumerateSwapchainImages(XrSwapchain c, uint32_t cap, uint32_t *n, XrSwapchainImageBaseHeader *images)
{
	XrSwapchainImageOpenGLKHR *gl = (XrSwapchainImageOpenGLKHR *)images;
	*n = 3;
	for (uint32_t i = 0; i < cap && i < 3; i++) gl[i].image = ((swapchain_t *)c)->images[i];
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrAcquireSwapchainImage(XrSwapchain c, const XrSwapchainImageAcquireInfo *i, uint32_t *out)
{
	swapchain_t *chain = (swapchain_t *)c;
	*out = chain->next;
	chain->next = (chain->next + 1) % 3;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrWaitSwapchainImage(XrSwapchain c, const XrSwapchainImageWaitInfo *i) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrReleaseSwapchainImage(XrSwapchain c, const XrSwapchainImageReleaseInfo *i) { return XR_SUCCESS; }

/* input */
EXPORT XrResult XRAPI_CALL xrCreateActionSet(XrInstance i, const XrActionSetCreateInfo *info, XrActionSet *out) { *out = (XrActionSet)1; return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrCreateAction(XrActionSet s, const XrActionCreateInfo *info, XrAction *out)
{
	named_action *a = calloc(1, sizeof(*a));
	strncpy(a->name, info->actionName, sizeof(a->name) - 1);
	*out = (XrAction)a;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrSuggestInteractionProfileBindings(XrInstance i, const XrInteractionProfileSuggestedBinding *b) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrAttachSessionActionSets(XrSession s, const XrSessionActionSetsAttachInfo *i) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrSyncActions(XrSession s, const XrActionsSyncInfo *i) { return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrGetCurrentInteractionProfile(XrSession s, XrPath p, XrInteractionProfileState *st) { st->interactionProfile = XR_NULL_PATH; return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrEnumerateBoundSourcesForAction(XrSession s, const XrBoundSourcesForActionEnumerateInfo *i, uint32_t cap, uint32_t *n, XrPath *p) { *n = 0; return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrGetInputSourceLocalizedName(XrSession s, const XrInputSourceLocalizedNameGetInfo *i, uint32_t cap, uint32_t *n, char *b) { *n = 1; if (cap) b[0] = 0; return XR_SUCCESS; }

static int ActionTrack(XrAction action)
{
	static const struct { const char *name; int track; } map[] = { { "index_left", TRIGGER_L }, { "index_right", TRIGGER_R },
		{ "menu_action", MENU }, { "button_a", A }, { "button_b", B }, { "button_x", X }, { "button_y", Y }, { "grip_left", GRIP_L },
		{ "grip_right", GRIP_R }, { "move_on_left_joy", MOVE }, { "move_on_right_joy", TURN }, { "thumbstick_left", STICK_L },
		{ "thumbstick_right", STICK_R }, { "hand_pose_left", LEFT }, { "hand_pose_right", RIGHT } };
	for (size_t i = 0; i < ARRAY(map); i++) if (!strcmp(map[i].name, ((named_action *)action)->name)) return map[i].track;
	return MENU;
}
EXPORT XrResult XRAPI_CALL xrGetActionStateBoolean(XrSession s, const XrActionStateGetInfo *i, XrActionStateBoolean *st)
{
	float v[5];
	Track(ActionTrack(i->action), v);
	st->currentState = v[0] > 0.5f;
	st->isActive = XR_TRUE;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrGetActionStateFloat(XrSession s, const XrActionStateGetInfo *i, XrActionStateFloat *st)
{
	float v[5];
	Track(ActionTrack(i->action), v);
	st->currentState = v[0];
	st->isActive = XR_TRUE;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrGetActionStateVector2f(XrSession s, const XrActionStateGetInfo *i, XrActionStateVector2f *st)
{
	float v[5];
	Track(ActionTrack(i->action), v);
	st->currentState = (XrVector2f){ v[0], v[1] };
	st->isActive = XR_TRUE;
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrGetActionStatePose(XrSession s, const XrActionStateGetInfo *i, XrActionStatePose *st) { st->isActive = XR_TRUE; return XR_SUCCESS; }
EXPORT XrResult XRAPI_CALL xrApplyHapticFeedback(XrSession s, const XrHapticActionInfo *i, const XrHapticBaseHeader *h)
{
	const XrHapticVibration *v = (const XrHapticVibration *)h;
	if (v->amplitude < 0 || v->amplitude > 1 || (v->duration <= 0 && v->duration != XR_MIN_HAPTIC_DURATION))
		return XR_ERROR_VALIDATION_FAILURE; /* as SteamVR does */
	fprintf(stderr, "[fake xr] buzz %s %.2f\n", ((named_action *)i->action)->name, ((const XrHapticVibration *)h)->amplitude);
	return XR_SUCCESS;
}
EXPORT XrResult XRAPI_CALL xrStopHapticFeedback(XrSession s, const XrHapticActionInfo *i) { return XR_SUCCESS; }
