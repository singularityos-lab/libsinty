#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <pulse/pulseaudio.h>

typedef void (*SintyPulseEvent)(int kind, const void *record, void *data);

enum {
	SINTY_PULSE_READY = 1,
	SINTY_PULSE_FAILED = 2,
	SINTY_PULSE_CHANGED = 3,
	SINTY_PULSE_SERVER = 4,
	SINTY_PULSE_SINK = 5,
	SINTY_PULSE_SINKS_END = 6,
	SINTY_PULSE_SOURCE = 7,
	SINTY_PULSE_SOURCES_END = 8,
	SINTY_PULSE_INPUT = 9,
	SINTY_PULSE_INPUTS_END = 10,
	SINTY_PULSE_DEFAULT_SINK = 11,
	SINTY_PULSE_DEFAULT_SOURCE = 12,
	SINTY_PULSE_MODULE = 13,
	SINTY_PULSE_MODULES_END = 14,
	SINTY_PULSE_MODULE_LOADED = 15,
	SINTY_PULSE_DONE = 16,
	SINTY_PULSE_SERVER_GONE = 17,
};

enum {
	SINTY_PULSE_NAME = 0,
	SINTY_PULSE_DESCRIPTION = 1,
	SINTY_PULSE_FORM_FACTOR = 2,
	SINTY_PULSE_PORT = 3,
	SINTY_PULSE_APP_NAME = 4,
	SINTY_PULSE_APP_ICON = 5,
	SINTY_PULSE_PID = 6,
	SINTY_PULSE_BINARY = 7,
	SINTY_PULSE_APP_ID = 8,
	SINTY_PULSE_ROLE = 9,
	SINTY_PULSE_ARGUMENT = 10,
	SINTY_PULSE_DEFAULT_SINK_NAME = 11,
	SINTY_PULSE_DEFAULT_SOURCE_NAME = 12,
	SINTY_PULSE_TEXTS = 13,
};

enum {
	SINTY_PULSE_INDEX = 0,
	SINTY_PULSE_AUX = 1,
	SINTY_PULSE_CHANNELS = 2,
	SINTY_PULSE_VOLUME = 3,
	SINTY_PULSE_MUTE = 4,
	SINTY_PULSE_NUMBERS = 5,
};

typedef struct {
	const char *texts[SINTY_PULSE_TEXTS];
	double numbers[SINTY_PULSE_NUMBERS];
} SintyPulseRecord;

typedef struct SintyPulseQueued {
	struct SintyPulseQueued *next;
	int kind;
	SintyPulseRecord record;
} SintyPulseQueued;

typedef struct {
	pa_threaded_mainloop *loop;
	pa_context *context;
	SintyPulseEvent event;
	void *data;
	int wake;
	pthread_mutex_t lock;
	SintyPulseQueued *head;
	SintyPulseQueued *tail;
} SintyPulse;

typedef struct {
	SintyPulse *pulse;
	pa_context *context;
	int kind;
} SintyPulseRequest;

const char *
sinty_pulse_record_text(const void *record, int field)
{
	const SintyPulseRecord *values = record;

	if (!values || field < 0 || field >= SINTY_PULSE_TEXTS)
		return "";
	return values->texts[field] ? values->texts[field] : "";
}

double
sinty_pulse_record_number(const void *record, int field)
{
	const SintyPulseRecord *values = record;

	if (!values || field < 0 || field >= SINTY_PULSE_NUMBERS)
		return 0;
	return values->numbers[field];
}

double
sinty_pulse_invalid_index(void)
{
	return (double)PA_INVALID_INDEX;
}

static SintyPulseRequest *
request_new(SintyPulse *pulse, int kind)
{
	SintyPulseRequest *request = calloc(1, sizeof(*request));

	request->pulse = pulse;
	request->context = pulse->context;
	request->kind = kind;
	return request;
}

static int
request_stale(SintyPulseRequest *request, pa_context *context)
{
	return request->pulse->context != context ||
		request->context != context;
}

static void
emit(SintyPulse *pulse, int kind, const SintyPulseRecord *record)
{
	SintyPulseQueued *queued = calloc(1, sizeof(*queued));
	uint64_t one = 1;

	if (!queued)
		return;
	queued->kind = kind;
	if (record) {
		for (int field = 0; field < SINTY_PULSE_TEXTS; field++)
			queued->record.texts[field] = record->texts[field] ?
				strdup(record->texts[field]) : NULL;
		memcpy(queued->record.numbers, record->numbers,
			sizeof(record->numbers));
	}
	pthread_mutex_lock(&pulse->lock);
	if (pulse->tail)
		pulse->tail->next = queued;
	else
		pulse->head = queued;
	pulse->tail = queued;
	pthread_mutex_unlock(&pulse->lock);
	if (write(pulse->wake, &one, sizeof(one)) < 0)
		return;
}

static void
release_queued(SintyPulseQueued *queued)
{
	for (int field = 0; field < SINTY_PULSE_TEXTS; field++)
		free((char *)queued->record.texts[field]);
	free(queued);
}

int
sinty_pulse_wake_fd(void *handle)
{
	SintyPulse *pulse = handle;

	return pulse->wake;
}

void
sinty_pulse_dispatch(void *handle)
{
	SintyPulse *pulse = handle;
	uint64_t count;
	SintyPulseQueued *queued;

	if (read(pulse->wake, &count, sizeof(count)) < 0)
		count = 0;
	pthread_mutex_lock(&pulse->lock);
	queued = pulse->head;
	pulse->head = NULL;
	pulse->tail = NULL;
	pthread_mutex_unlock(&pulse->lock);
	while (queued) {
		SintyPulseQueued *next = queued->next;

		pulse->event(queued->kind, &queued->record, pulse->data);
		release_queued(queued);
		queued = next;
	}
}

static void
drop(pa_operation *operation)
{
	if (operation)
		pa_operation_unref(operation);
}

static double
average(const pa_cvolume *volume)
{
	double total = 0;

	if (volume->channels == 0)
		return 0;
	for (unsigned index = 0; index < volume->channels; index++)
		total += volume->values[index];
	return total / volume->channels;
}

static void
fill_device(SintyPulseRecord *record, uint32_t index, const char *name,
		const char *description, pa_proplist *properties,
		const pa_cvolume *volume, int mute)
{
	record->texts[SINTY_PULSE_NAME] = name;
	record->texts[SINTY_PULSE_DESCRIPTION] = description;
	record->texts[SINTY_PULSE_FORM_FACTOR] =
		pa_proplist_gets(properties, "device.form_factor");
	record->numbers[SINTY_PULSE_INDEX] = index;
	record->numbers[SINTY_PULSE_CHANNELS] = volume->channels;
	record->numbers[SINTY_PULSE_VOLUME] = average(volume);
	record->numbers[SINTY_PULSE_MUTE] = mute != 0;
}

static void
on_server(pa_context *context, const pa_server_info *info, void *userdata)
{
	SintyPulseRequest *request = userdata;
	SintyPulseRecord record = { 0 };

	if (request_stale(request, context)) {
		free(request);
		return;
	}
	if (!info) {
		emit(request->pulse, SINTY_PULSE_SERVER_GONE, NULL);
		free(request);
		return;
	}
	record.texts[SINTY_PULSE_DEFAULT_SINK_NAME] = info->default_sink_name;
	record.texts[SINTY_PULSE_DEFAULT_SOURCE_NAME] =
		info->default_source_name;
	emit(request->pulse, SINTY_PULSE_SERVER, &record);
	free(request);
}

static void
on_sink(pa_context *context, const pa_sink_info *info, int eol, void *userdata)
{
	SintyPulseRequest *request = userdata;
	SintyPulseRecord record = { 0 };

	if (eol != 0) {
		if (!request_stale(request, context) &&
				request->kind == SINTY_PULSE_SINK)
			emit(request->pulse, SINTY_PULSE_SINKS_END, NULL);
		free(request);
		return;
	}
	if (request_stale(request, context))
		return;
	if (!info)
		return;
	fill_device(&record, info->index, info->name, info->description,
		info->proplist, &info->volume, info->mute);
	if (info->active_port)
		record.texts[SINTY_PULSE_PORT] = info->active_port->name;
	emit(request->pulse, request->kind, &record);
}

static void
on_source(pa_context *context, const pa_source_info *info, int eol,
		void *userdata)
{
	SintyPulseRequest *request = userdata;
	SintyPulseRecord record = { 0 };

	if (eol != 0) {
		if (!request_stale(request, context) &&
				request->kind == SINTY_PULSE_SOURCE)
			emit(request->pulse, SINTY_PULSE_SOURCES_END, NULL);
		free(request);
		return;
	}
	if (request_stale(request, context))
		return;
	if (!info)
		return;
	fill_device(&record, info->index, info->name, info->description,
		info->proplist, &info->volume, info->mute);
	record.numbers[SINTY_PULSE_AUX] = info->monitor_of_sink;
	emit(request->pulse, request->kind, &record);
}

static void
on_input(pa_context *context, const pa_sink_input_info *info, int eol,
		void *userdata)
{
	SintyPulseRequest *request = userdata;
	SintyPulseRecord record = { 0 };

	if (eol != 0) {
		if (!request_stale(request, context))
			emit(request->pulse, SINTY_PULSE_INPUTS_END, NULL);
		free(request);
		return;
	}
	if (request_stale(request, context))
		return;
	if (!info)
		return;
	record.texts[SINTY_PULSE_NAME] = info->name;
	record.texts[SINTY_PULSE_APP_NAME] =
		pa_proplist_gets(info->proplist, PA_PROP_APPLICATION_NAME);
	record.texts[SINTY_PULSE_APP_ICON] =
		pa_proplist_gets(info->proplist, PA_PROP_APPLICATION_ICON_NAME);
	record.texts[SINTY_PULSE_PID] =
		pa_proplist_gets(info->proplist, PA_PROP_APPLICATION_PROCESS_ID);
	record.texts[SINTY_PULSE_BINARY] =
		pa_proplist_gets(info->proplist,
			PA_PROP_APPLICATION_PROCESS_BINARY);
	record.texts[SINTY_PULSE_APP_ID] =
		pa_proplist_gets(info->proplist, PA_PROP_APPLICATION_ID);
	record.texts[SINTY_PULSE_ROLE] =
		pa_proplist_gets(info->proplist, PA_PROP_MEDIA_ROLE);
	record.numbers[SINTY_PULSE_INDEX] = info->index;
	record.numbers[SINTY_PULSE_AUX] = info->sink;
	record.numbers[SINTY_PULSE_CHANNELS] = info->volume.channels;
	record.numbers[SINTY_PULSE_VOLUME] = average(&info->volume);
	record.numbers[SINTY_PULSE_MUTE] = info->mute != 0;
	emit(request->pulse, SINTY_PULSE_INPUT, &record);
}

static void
on_module(pa_context *context, const pa_module_info *info, int eol,
		void *userdata)
{
	SintyPulseRequest *request = userdata;
	SintyPulseRecord record = { 0 };

	if (eol != 0) {
		if (!request_stale(request, context))
			emit(request->pulse, SINTY_PULSE_MODULES_END, NULL);
		free(request);
		return;
	}
	if (request_stale(request, context))
		return;
	if (!info)
		return;
	record.texts[SINTY_PULSE_NAME] = info->name;
	record.texts[SINTY_PULSE_ARGUMENT] = info->argument;
	record.numbers[SINTY_PULSE_INDEX] = info->index;
	emit(request->pulse, SINTY_PULSE_MODULE, &record);
}

static void
on_loaded(pa_context *context, uint32_t index, void *userdata)
{
	SintyPulseRequest *request = userdata;
	SintyPulseRecord record = { 0 };

	if (!request_stale(request, context)) {
		record.numbers[SINTY_PULSE_INDEX] = index;
		emit(request->pulse, SINTY_PULSE_MODULE_LOADED, &record);
	}
	free(request);
}

static void
on_done(pa_context *context, int success, void *userdata)
{
	SintyPulseRequest *request = userdata;
	SintyPulseRecord record = { 0 };

	if (!request_stale(request, context)) {
		record.numbers[SINTY_PULSE_MUTE] = success != 0;
		emit(request->pulse, SINTY_PULSE_DONE, &record);
	}
	free(request);
}

static void
on_subscription(pa_context *context, pa_subscription_event_type_t type,
		uint32_t index, void *userdata)
{
	SintyPulse *pulse = userdata;

	(void)type;
	(void)index;
	if (pulse->context != context)
		return;
	emit(pulse, SINTY_PULSE_CHANGED, NULL);
}

static void
on_state(pa_context *context, void *userdata)
{
	SintyPulse *pulse = userdata;
	pa_context_state_t state = pa_context_get_state(context);

	if (pulse->context != context)
		return;
	if (state == PA_CONTEXT_READY) {
		pa_context_set_subscribe_callback(context, on_subscription,
			pulse);
		drop(pa_context_subscribe(context,
			PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SOURCE |
			PA_SUBSCRIPTION_MASK_SINK_INPUT |
			PA_SUBSCRIPTION_MASK_SERVER, NULL, NULL));
		emit(pulse, SINTY_PULSE_READY, NULL);
		return;
	}
	if (state == PA_CONTEXT_FAILED || state == PA_CONTEXT_TERMINATED)
		emit(pulse, SINTY_PULSE_FAILED, NULL);
}

void *
sinty_pulse_new(SintyPulseEvent event, void *data)
{
	SintyPulse *pulse = calloc(1, sizeof(*pulse));

	if (!pulse)
		return NULL;
	pulse->wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
	pulse->loop = pa_threaded_mainloop_new();
	if (pulse->wake < 0 || !pulse->loop ||
			pa_threaded_mainloop_start(pulse->loop) < 0) {
		if (pulse->loop)
			pa_threaded_mainloop_free(pulse->loop);
		if (pulse->wake >= 0)
			close(pulse->wake);
		free(pulse);
		return NULL;
	}
	pthread_mutex_init(&pulse->lock, NULL);
	pulse->event = event;
	pulse->data = data;
	return pulse;
}

void
sinty_pulse_connect(void *handle)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	if (pulse->context) {
		pa_context_set_state_callback(pulse->context, NULL, NULL);
		pa_context_set_subscribe_callback(pulse->context, NULL, NULL);
		pa_context_disconnect(pulse->context);
		pa_context_unref(pulse->context);
	}
	pulse->context = pa_context_new(
		pa_threaded_mainloop_get_api(pulse->loop), "Singularity Desktop");
	pa_context_set_state_callback(pulse->context, on_state, pulse);
	pa_context_connect(pulse->context, NULL, 0, NULL);
	pa_threaded_mainloop_unlock(pulse->loop);
}

int
sinty_pulse_ready(void *handle)
{
	SintyPulse *pulse = handle;
	int ready;

	pa_threaded_mainloop_lock(pulse->loop);
	ready = pulse->context &&
		pa_context_get_state(pulse->context) == PA_CONTEXT_READY;
	pa_threaded_mainloop_unlock(pulse->loop);
	return ready;
}

#define REQUEST(pulse, kind) request_new(pulse, kind)

void
sinty_pulse_server_info(void *handle)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_get_server_info(pulse->context, on_server,
		REQUEST(pulse, SINTY_PULSE_SERVER)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_list_sinks(void *handle)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_get_sink_info_list(pulse->context, on_sink,
		REQUEST(pulse, SINTY_PULSE_SINK)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_list_sources(void *handle)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_get_source_info_list(pulse->context, on_source,
		REQUEST(pulse, SINTY_PULSE_SOURCE)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_list_inputs(void *handle)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_get_sink_input_info_list(pulse->context, on_input,
		REQUEST(pulse, SINTY_PULSE_INPUT)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_default_sink(void *handle, const char *name)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_get_sink_info_by_name(pulse->context, name, on_sink,
		REQUEST(pulse, SINTY_PULSE_DEFAULT_SINK)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_default_source(void *handle, const char *name)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_get_source_info_by_name(pulse->context, name,
		on_source, REQUEST(pulse, SINTY_PULSE_DEFAULT_SOURCE)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

static pa_cvolume
volume_of(int channels, double percent)
{
	pa_cvolume volume;
	uint32_t value = (uint32_t)((percent / 100.0) * 65536.0);

	pa_cvolume_init(&volume);
	volume.channels = channels > 0 && channels <= (int)PA_CHANNELS_MAX ?
		channels : 2;
	for (unsigned index = 0; index < volume.channels; index++)
		volume.values[index] = value;
	return volume;
}

void
sinty_pulse_set_sink_volume(void *handle, uint32_t index, int channels,
		double percent)
{
	SintyPulse *pulse = handle;
	pa_cvolume volume = volume_of(channels, percent);

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_set_sink_volume_by_index(pulse->context, index,
		&volume, NULL, NULL));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_set_sink_mute(void *handle, uint32_t index, int mute)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_set_sink_mute_by_index(pulse->context, index, mute,
		NULL, NULL));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_set_source_volume(void *handle, uint32_t index, int channels,
		double percent)
{
	SintyPulse *pulse = handle;
	pa_cvolume volume = volume_of(channels, percent);

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_set_source_volume_by_index(pulse->context, index,
		&volume, NULL, NULL));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_set_source_mute(void *handle, uint32_t index, int mute)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_set_source_mute_by_index(pulse->context, index, mute,
		NULL, NULL));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_set_input_volume(void *handle, uint32_t index, int channels,
		double percent)
{
	SintyPulse *pulse = handle;
	pa_cvolume volume = volume_of(channels, percent);

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_set_sink_input_volume(pulse->context, index, &volume,
		NULL, NULL));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_set_input_mute(void *handle, uint32_t index, int mute)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_set_sink_input_mute(pulse->context, index, mute,
		on_done, REQUEST(pulse, SINTY_PULSE_DONE)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_move_input(void *handle, uint32_t index, const char *sink)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_move_sink_input_by_name(pulse->context, index, sink,
		on_done, REQUEST(pulse, SINTY_PULSE_DONE)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_set_default_sink(void *handle, const char *name)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_set_default_sink(pulse->context, name, NULL, NULL));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_set_default_source(void *handle, const char *name)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_set_default_source(pulse->context, name, NULL, NULL));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_list_modules(void *handle)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_get_module_info_list(pulse->context, on_module,
		REQUEST(pulse, SINTY_PULSE_MODULE)));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_unload_module(void *handle, uint32_t index)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_unload_module(pulse->context, index, NULL, NULL));
	pa_threaded_mainloop_unlock(pulse->loop);
}

void
sinty_pulse_load_module(void *handle, const char *name, const char *argument)
{
	SintyPulse *pulse = handle;

	pa_threaded_mainloop_lock(pulse->loop);
	drop(pa_context_load_module(pulse->context, name, argument, on_loaded,
		REQUEST(pulse, SINTY_PULSE_MODULE_LOADED)));
	pa_threaded_mainloop_unlock(pulse->loop);
}
