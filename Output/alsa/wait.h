#ifndef ALSA_WAIT_H
#define ALSA_WAIT_H

#include <errno.h>
#include <poll.h>

static pthread_mutex_t alsa_wait_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t alsa_wait_cond = PTHREAD_COND_INITIALIZER;
static gboolean alsa_wait_active;
static struct pollfd *alsa_poll_fds;
static unsigned short *alsa_poll_revents;
static int alsa_poll_capacity;

static void alsa_poll_reserve_locked(int nfds)
{
	if (nfds <= alsa_poll_capacity)
		return;
	alsa_poll_fds = g_renew(struct pollfd, alsa_poll_fds, nfds);
	alsa_poll_revents = g_renew(unsigned short, alsa_poll_revents, nfds);
	alsa_poll_capacity = nfds;
}

static void alsa_poll_cleanup(void)
{
	pthread_mutex_lock(&alsa_wait_lock);
	g_free(alsa_poll_fds);
	g_free(alsa_poll_revents);
	alsa_poll_fds = NULL;
	alsa_poll_revents = NULL;
	alsa_poll_capacity = 0;
	pthread_mutex_unlock(&alsa_wait_lock);
}

static void alsa_wake_waiter_locked(void)
{
	if (!alsa_wait_active)
		return;
	if (core)
		output_core_wake(core);
	while (alsa_wait_active)
		pthread_cond_wait(&alsa_wait_cond, &alsa_mutex);
}

static gboolean alsa_wait_writable(void *ctx, int timeout_us)
{
	gboolean ready = FALSE;
	snd_pcm_t *pcm;
	int npfds, total, wake_fd, timeout_ms, rc, i;
	(void) ctx;
	timeout_ms = timeout_us < 0 ? -1 : MAX(timeout_us / 1000, 1);
	wake_fd = output_core_wake_fd(core);
	pthread_mutex_lock(&alsa_wait_lock);
	pthread_mutex_lock(&alsa_mutex);
	if (!alsa_pcm)
		goto out;
	/* Bypass polling for underruns, dead states and a remembered
	   error: the write rechecks whether the device has recovered. */
	if (alsa_gone || snd_pcm_state(alsa_pcm) == SND_PCM_STATE_PREPARED ||
	    snd_pcm_state(alsa_pcm) == SND_PCM_STATE_SETUP ||
	    snd_pcm_state(alsa_pcm) == SND_PCM_STATE_XRUN ||
	    snd_pcm_state(alsa_pcm) == SND_PCM_STATE_DISCONNECTED) {
		ready = TRUE;
		goto out;
	}
	npfds = snd_pcm_poll_descriptors_count(alsa_pcm);
	if (npfds <= 0)
	{
		ready = TRUE;
		goto out;
	}
	total = npfds + (wake_fd >= 0 ? 1 : 0);
	alsa_poll_reserve_locked(total);
	snd_pcm_poll_descriptors(alsa_pcm, alsa_poll_fds, npfds);
	for (i = 0; i < total; i++)
		alsa_poll_fds[i].revents = 0;
	if (wake_fd >= 0)
	{
		alsa_poll_fds[npfds].fd = wake_fd;
		alsa_poll_fds[npfds].events = POLLIN;
	}
	pcm = alsa_pcm;
	alsa_wait_active = TRUE;
	pthread_mutex_unlock(&alsa_mutex);
	do
		rc = poll(alsa_poll_fds, total, timeout_ms);
	while (rc < 0 && errno == EINTR);
	pthread_mutex_lock(&alsa_mutex);
	alsa_wait_active = FALSE;
	pthread_cond_broadcast(&alsa_wait_cond);
	if (rc > 0 && !(wake_fd >= 0 &&
			alsa_poll_fds[npfds].revents != 0) &&
	    alsa_pcm == pcm)
	{
		snd_pcm_poll_descriptors_revents(alsa_pcm, alsa_poll_fds,
						 npfds, alsa_poll_revents);
		for (i = 0; i < npfds; i++)
			if (alsa_poll_revents[i] != 0)
			{
				ready = TRUE;
				break;
			}
	}
out:
	pthread_mutex_unlock(&alsa_mutex);
	pthread_mutex_unlock(&alsa_wait_lock);
	return ready;
}

#endif
