/*
 * filepicker.c - libgxfilepicker.so (LD_PRELOAD): bridges Firefox's GTK3
 * file chooser (GtkFileChooserNative / GtkFileChooserDialog) to the Nintendo
 * Switch's built-in SD card file picker overlay (gx/overlay.c + host_nx.c).
 *
 * Without this shim, clicking <input type="file"> on a website tries to talk
 * to org.freedesktop.portal.Desktop (unavailable on Switch) or opens a second
 * GTK toplevel dialog that gx/wl.c cannot display.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Host thunks provided by guest/hostlib.c -> host_nx.c / host_posix.c. */
long gx_file_pick_open(void);
long gx_file_pick_poll(char *out, long cap);

#define GTK_FILE_CHOOSER_ACTION_OPEN 0
#define GTK_FILE_CHOOSER_ACTION_SAVE 1
#define GTK_RESPONSE_ACCEPT (-3)
#define GTK_RESPONSE_CANCEL (-6)

typedef unsigned long GType;
typedef int gboolean;
typedef unsigned int guint;
typedef int (*GSourceFunc)(void *user_data);

static void *active_chooser;
static guint poll_source_id;
static int emitting_response;
static char active_path[1100];

static void *sym_default(const char *name)
{
	return dlsym(RTLD_DEFAULT, name);
}

#define G_SIGNAL_MATCH_ID   (1 << 0)
#define G_SIGNAL_MATCH_DATA (1 << 4)

static void emit_response(void *chooser, int response_id)
{
	void (*fn_emit)(void *, const char *, ...) = sym_default("g_signal_emit_by_name");
	void *(*fn_ref)(void *) = sym_default("g_object_ref");
	void (*fn_unref)(void *) = sym_default("g_object_unref");
	GType (*fn_dialog_type)(void) = sym_default("gtk_dialog_get_type");
	guint (*fn_lookup)(const char *, GType) = sym_default("g_signal_lookup");
	guint (*fn_disconnect)(void *, int, guint, guint, void *, void *, void *) =
		sym_default("g_signal_handlers_disconnect_matched");

	if (!fn_emit || !chooser)
		return;
	if (fn_ref)
		fn_ref(chooser);
	/* GtkFileChooserDialog binds its own internal response_cb (with user_data
	 * equal to the dialog or NULL) which calls _gtk_file_chooser_embed_should_respond()
	 * and stops the "response" emission when the hidden GTK widget has no selection.
	 * Disconnect GTK's internal handler (Firefox passes nsFilePicker* as data) and
	 * guard g_signal_stop_emission_by_name while emitting. */
	if (fn_dialog_type && fn_lookup && fn_disconnect) {
		guint sig_id = fn_lookup("response", fn_dialog_type());
		if (sig_id) {
			fn_disconnect(chooser, G_SIGNAL_MATCH_ID | G_SIGNAL_MATCH_DATA,
				      sig_id, 0, NULL, NULL, chooser);
			fn_disconnect(chooser, G_SIGNAL_MATCH_ID | G_SIGNAL_MATCH_DATA,
				      sig_id, 0, NULL, NULL, NULL);
		}
	}
	emitting_response = 1;
	fn_emit(chooser, "response", response_id);
	emitting_response = 0;
	if (fn_unref)
		fn_unref(chooser);
}

void g_signal_stop_emission_by_name(void *instance, const char *detailed_signal)
{
	static void (*real_stop)(void *, const char *);

	if (emitting_response && instance == active_chooser &&
	    detailed_signal && !strcmp(detailed_signal, "response"))
		return;
	if (!real_stop)
		real_stop = dlsym(RTLD_NEXT, "g_signal_stop_emission_by_name");
	if (real_stop)
		real_stop(instance, detailed_signal);
}

void g_signal_stop_emission(void *instance, guint signal_id, guint detail)
{
	static void (*real_stop)(void *, guint, guint);

	if (emitting_response && instance == active_chooser)
		return;
	if (!real_stop)
		real_stop = dlsym(RTLD_NEXT, "g_signal_stop_emission");
	if (real_stop)
		real_stop(instance, signal_id, detail);
}

static int poll_picker_cb(void *data)
{
	char buf[1100];
	long st;

	if (data != active_chooser) {
		poll_source_id = 0;
		return 0;
	}
	buf[0] = 0;
	st = gx_file_pick_poll(buf, (long)sizeof(buf));
	if (st == 0)
		return 1;   /* still picking in Switch overlay */
	poll_source_id = 0;
	if (st > 0 && buf[0]) {
		snprintf(active_path, sizeof(active_path), "%s", buf);
		emit_response(data, GTK_RESPONSE_ACCEPT);
	} else {
		active_path[0] = 0;
		emit_response(data, GTK_RESPONSE_CANCEL);
	}
	return 0;
}

static int save_accept_cb(void *data)
{
	if (data != active_chooser) {
		poll_source_id = 0;
		return 0;
	}
	poll_source_id = 0;
	emit_response(data, GTK_RESPONSE_ACCEPT);
	return 0;
}

static void cancel_pending(void *chooser)
{
	gboolean (*fn_remove)(guint) = sym_default("g_source_remove");

	if (chooser != active_chooser)
		return;
	if (poll_source_id && fn_remove)
		fn_remove(poll_source_id);
	poll_source_id = 0;
	active_chooser = NULL;
	active_path[0] = 0;
}

static int start_switch_picker(void *chooser)
{
	int (*fn_get_action)(void *) = sym_default("gtk_file_chooser_get_action");
	guint (*fn_timeout_add)(guint, GSourceFunc, void *) = sym_default("g_timeout_add");
	guint (*fn_idle_add)(GSourceFunc, void *) = sym_default("g_idle_add");
	int action;

	if (!fn_get_action || !fn_timeout_add)
		return 0;
	action = fn_get_action(chooser);

	if (action == GTK_FILE_CHOOSER_ACTION_SAVE) {
		char *(*fn_get_name)(void *) = sym_default("gtk_file_chooser_get_current_name");
		void (*fn_no_confirm)(void *, gboolean) = sym_default("gtk_file_chooser_set_do_overwrite_confirmation");
		void (*fn_gfree)(void *) = sym_default("g_free");
		char *name = fn_get_name ? fn_get_name(chooser) : NULL;
		const char *base = (name && name[0]) ? name : "download.bin";

		while (*base == '/')
			base++;
		if (!*base)
			base = "download.bin";
		if (fn_no_confirm)
			fn_no_confirm(chooser, 0);
		if (active_chooser)
			cancel_pending(active_chooser);
		active_chooser = chooser;
		snprintf(active_path, sizeof(active_path), "/root/Downloads/%s", base);
		if (name && fn_gfree)
			fn_gfree(name);
		if (fn_idle_add)
			poll_source_id = fn_idle_add(save_accept_cb, chooser);
		else
			poll_source_id = fn_timeout_add(10, save_accept_cb, chooser);
		return 1;
	}

	if (action != GTK_FILE_CHOOSER_ACTION_OPEN)
		return 0;
	if (gx_file_pick_open() < 0)
		return 0;
	if (active_chooser)
		cancel_pending(active_chooser);
	active_chooser = chooser;
	active_path[0] = 0;
	poll_source_id = fn_timeout_add(30, poll_picker_cb, chooser);
	return 1;
}

static int is_instance_of(void *obj, GType type)
{
	gboolean (*fn_check)(void *, GType) = sym_default("g_type_check_instance_is_a");

	return obj && type && fn_check && fn_check(obj, type);
}

void gtk_native_dialog_show(void *self)
{
	static void (*real_show)(void *);
	static GType (*fn_chooser_type)(void);

	if (!real_show)
		real_show = dlsym(RTLD_NEXT, "gtk_native_dialog_show");
	if (!fn_chooser_type)
		fn_chooser_type = sym_default("gtk_file_chooser_get_type");
	if (fn_chooser_type && is_instance_of(self, fn_chooser_type()) && start_switch_picker(self))
		return;
	if (real_show)
		real_show(self);
}

void gtk_native_dialog_destroy(void *self)
{
	static void (*real_destroy)(void *);

	if (!real_destroy)
		real_destroy = dlsym(RTLD_NEXT, "gtk_native_dialog_destroy");
	cancel_pending(self);
	if (real_destroy)
		real_destroy(self);
}

void gtk_widget_show(void *widget)
{
	static void (*real_show)(void *);
	static GType (*fn_dialog_type)(void);
	static int checked_type;

	if (!real_show)
		real_show = dlsym(RTLD_NEXT, "gtk_widget_show");
	if (!checked_type) {
		fn_dialog_type = sym_default("gtk_file_chooser_dialog_get_type");
		checked_type = 1;
	}
	if (fn_dialog_type && is_instance_of(widget, fn_dialog_type()) && start_switch_picker(widget))
		return;
	if (real_show)
		real_show(widget);
}

void gtk_widget_destroy(void *widget)
{
	static void (*real_destroy)(void *);

	if (!real_destroy)
		real_destroy = dlsym(RTLD_NEXT, "gtk_widget_destroy");
	cancel_pending(widget);
	if (real_destroy)
		real_destroy(widget);
}

char *gtk_file_chooser_get_uri(void *chooser)
{
	static char *(*real_get_uri)(void *);

	if (chooser == active_chooser && active_path[0]) {
		char *(*fn_to_uri)(const char *, const char *, void **) = sym_default("g_filename_to_uri");

		if (fn_to_uri)
			return fn_to_uri(active_path, NULL, NULL);
	}
	if (!real_get_uri)
		real_get_uri = dlsym(RTLD_NEXT, "gtk_file_chooser_get_uri");
	return real_get_uri ? real_get_uri(chooser) : NULL;
}

char *gtk_file_chooser_get_filename(void *chooser)
{
	static char *(*real_get_filename)(void *);

	if (chooser == active_chooser && active_path[0]) {
		char *(*fn_strdup)(const char *) = sym_default("g_strdup");

		if (fn_strdup)
			return fn_strdup(active_path);
	}
	if (!real_get_filename)
		real_get_filename = dlsym(RTLD_NEXT, "gtk_file_chooser_get_filename");
	return real_get_filename ? real_get_filename(chooser) : NULL;
}

void *gtk_file_chooser_get_filenames(void *chooser)
{
	static void *(*real_get_filenames)(void *);

	if (chooser == active_chooser && active_path[0]) {
		char *(*fn_strdup)(const char *) = sym_default("g_strdup");
		void *(*fn_slist_append)(void *, void *) = sym_default("g_slist_append");

		if (fn_strdup && fn_slist_append)
			return fn_slist_append(NULL, fn_strdup(active_path));
	}
	if (!real_get_filenames)
		real_get_filenames = dlsym(RTLD_NEXT, "gtk_file_chooser_get_filenames");
	return real_get_filenames ? real_get_filenames(chooser) : NULL;
}

void *gtk_file_chooser_get_uris(void *chooser)
{
	static void *(*real_get_uris)(void *);

	if (chooser == active_chooser && active_path[0]) {
		char *(*fn_to_uri)(const char *, const char *, void **) = sym_default("g_filename_to_uri");
		void *(*fn_slist_append)(void *, void *) = sym_default("g_slist_append");

		if (fn_to_uri && fn_slist_append) {
			char *uri = fn_to_uri(active_path, NULL, NULL);
			if (uri)
				return fn_slist_append(NULL, uri);
		}
	}
	if (!real_get_uris)
		real_get_uris = dlsym(RTLD_NEXT, "gtk_file_chooser_get_uris");
	return real_get_uris ? real_get_uris(chooser) : NULL;
}
