# The story of XMMS

*From X11Amp in 1997 to a new life on modern Linux desktops.*

Before streaming services, before smartphones became our music players, and long before every application seemed to need an account, there was a wonderfully simple way to listen to music on Linux: open XMMS, load a playlist and press Play.

Three little windows, a glowing spectrum analyzer, a ten-band equalizer and whatever skin you happened to like that week. That was XMMS. It did not need to occupy your entire desktop to become one of its most recognizable inhabitants.

XMMS was more than a familiar-looking music player. It was a product of the early Linux desktop, a platform for remarkably inventive plugins and the starting point for several generations of open-source audio software. Its story begins in 1997, with a different name and a rather familiar face.

![The original XMMS interface in 2004, with a blue spectrum analyzer, a ten-band equalizer and a playlist containing Wilco songs and CD audio tracks.](assets/images/classic.png)

*XMMS in 2004. Screenshot by ShadowDragon, originally uploaded on 23 June 2004. Reproduced unchanged from [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:XMMS_(1).png) under the [GNU General Public License, version 2 or later](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html). See also the project's [image credits](https://github.com/xmms-classic/xmms-classic/blob/main/docs/images/README.md).*

## 1997: Linux gets its own little music player

In the late 1990s, MP3 was changing the way people listened to music on computers. A collection that once required a shelf of CDs could increasingly fit on a hard drive. On Windows, Winamp became one of the defining applications of this new habit. Linux users wanted something equally convenient.

Peter and Mikael Alm developed X11Amp, an MP3 player for the X Window System with an interface inspired by Winamp. The original XMMS developers later dated the project's tenth anniversary to 15 November 2007, placing its beginnings on 15 November 1997.[^prehistory][^news]

The surviving early records give us a glimpse of a project finding its feet. In May 1998, Debian developer Ben Gertzfield announced his intention to package X11Amp for Debian. At the time, the program could be redistributed but its source code was not available under a free-software license. By November, another Debian discussion was wrestling with its licensing and whether an older package could remain in the archive.[^debian1998][^debian1998nov]

The 1998 *Linux Sound Playing HOWTO* also described X11Amp as a beta MPEG audio player with a Winamp-like graphical interface. It named Mikael Alm, Thomas Nilsson and Olle Hallnäs as maintainers.[^howto]

Those records are a useful reminder that the story did not begin with a mature GPL project. X11Amp evolved into one. Some details of its earliest releases are now difficult to establish from original material, but its direction was already unmistakable: an easy-to-use graphical music player for Unix-like systems.

And yes, it looked like Winamp. The eventual XMMS README made the distinction with a smile: “We just borrowed the GUI! :)”[^readme] The implementation was its own, not a port of the Windows application.

## 1999: Goodbye X11Amp, hello XMMS

In June 1999, the project received a new name and commercial sponsorship. 4Front Technologies, the company behind the Open Sound System (OSS), began supporting development, and X11Amp became XMMS, the X MultiMedia System. A contemporary Slashdot announcement on 11 June reported the change alongside the availability of version 0.9 final.[^sponsor][^slashdot]

The new name reflected a broader ambition than playing MP3 files alone. XMMS was becoming an extensible multimedia application, with the ability to support different formats, audio systems and other functionality through plugins. Its eventual source distribution was licensed under the GNU General Public License.[^readme]

The name changed, but the compact player remained. That was an important part of its charm: improvements did not require throwing away the interface that listeners already knew.

XMMS also made its way into major Linux distributions. Red Hat Linux 6.1 listed XMMS 0.9.1 in its reference documentation, and Red Hat Linux 7.0 included version 1.2.2 in its package archive. By the time of Red Hat Linux 7.3, the official getting-started guide devoted a section to using XMMS for MP3 playback.[^redhat61][^redhat70][^redhat73]

For many users, it was no longer a program they had to go looking for. It was part of the Linux desktop experience.

## The golden years: a tiny player with a big personality

If you used XMMS around the turn of the millennium, you probably remember its three main windows: the player, the equalizer and the playlist editor. They could be arranged together or scattered across the desktop. You could keep the playlist tucked away and let the main player sit unobtrusively in a corner, or open everything and turn your desktop into a miniature hi-fi system.

XMMS had the essentials right where you wanted them: playback controls, shuffle, repeat, a seek slider, volume and balance. The graphic equalizer had ten frequency bands and a preamp. Playlists could be saved as ordinary M3U files, while the little display gave you a moving spectrum of the music.[^ljplugins][^readme]

It was also decidedly not a niche curiosity among Linux enthusiasts. In March 2004, *Linux Journal* reported that XMMS had won its readers' choice award for favorite audio tool four years running.[^ljplugins] The magazine's earlier coverage and Red Hat's documentation offer a more convincing picture of XMMS's popularity than any retrospective attempt to guess its install count.

### A new skin for every mood

One of the delights of XMMS was that it did not insist on looking like itself.

Its compatibility with classic Winamp skins gave Linux users access to an entire world of desktop customization. A player could look like a piece of brushed-metal stereo equipment, a futuristic dashboard or something that belonged on the bridge of a science-fiction spaceship. The music stayed the same, but the little machine playing it could change completely.

Skin support was already part of the X11Amp era; surviving project histories place Winamp skin support in version 0.7, released in May 1998.[^prehistory] By XMMS 1.x, changing skins was a normal feature documented in the program's README.[^readme]

The fixed layout of classic skins was both a limitation and an invitation to be creative. Artists had to work within a recognizable set of small graphical elements. The resulting designs could be elaborate without taking away the familiar playback controls.

Perhaps the best illustration of how personal a player could become is a detail in the original documentation: XMMS even offered a setting to select a random skin on startup.[^readme] Why settle on one look when you could be surprised every time you opened it?

### Plugins: the real secret behind XMMS

Under the colorful bitmap graphics was an architecture that gave independent developers considerable freedom. XMMS divided its extensions into five principal categories:[^readme][^architecture]

- **Input plugins** recognized and decoded media.
- **Output plugins** delivered audio to a sound system or another destination.
- **Effect plugins** altered the audio during playback.
- **Visualization plugins** turned sound into moving graphics.
- **General plugins** extended the player with additional behavior and tools.

This design meant that an improvement to audio decoding or a new visualizer did not necessarily require rewriting the whole player. In its original era, XMMS could handle MP3, Ogg Vorbis, WAV, CD audio and tracker music through its available plugins. Linux and Unix sound systems such as OSS, ALSA, EsounD and aRts were supported by different output modules.[^redhat73][^ljplugins]

Third-party developers took things considerably further. In his 2004 *Linux Journal* article, Dave Phillips introduced an alternative equalizer with up to 31 bands, a plugin based on libsndfile for additional audio formats, an MPlayer-based video plugin and a LADSPA host for real-time audio effects. XMMS could even write its audio output to a WAV file instead of the sound device.[^ljplugins]

The old FreeBSD package archives tell a similar story. Among the XMMS packages in 2004 were extensions for MIDI and additional file formats, as well as utilities and visualizations.[^freebsd]

It was possible to start with a lightweight player and turn it into something rather more eccentric. If all you needed was music, it was there. If you wanted to experiment with reverb, tracker modules or animated graphics, there was likely a plugin worth investigating.

## 2003–2005: When the family tree began to branch

The same architecture that made XMMS so extensible eventually complicated its future. XMMS was built with GTK+ 1.x, a toolkit that belonged to the first generation of mainstream Linux graphical applications. As Linux desktops moved toward GTK+ 2, simply replacing the toolkit was not a trivial upgrade.

The player and its plugins shared a process. Plugins could create their own GTK+ dialogs, and their interfaces were closely coupled to the original player's C structures. Moving the player to a new, incompatible GTK major version therefore also affected the existing plugin ecosystem.[^architecture][^fsm]

Several projects responded to this challenge in different ways.

### Beep Media Player and Audacious

Around 2003, a GTK+ 2 port of XMMS emerged as Beep Media Player, or BMP. Archived SourceForge releases from November 2003 show the project already distributing early builds. In 2005, BMP's developers moved on to a different player project; the code lineage continued as Audacious.[^bmp][^audacious]

Audacious carried forward parts of the XMMS experience, including its familiar skinned interface. Over time, however, its core was extensively rewritten, and it developed additional GTK and Qt interfaces. Its own [history page](https://audacious-media-player.org/history) provides an excellent account of that evolution, and the project even hosts the final XMMS and BMP source archives for posterity.[^audacious]

### XMMS2: a different idea of a music player

XMMS2 took another route. Rather than simply adapting the old graphical player to a newer toolkit, it adopted a client-server design. A music playback service could run independently of the interface used to control it, allowing different graphical and command-line clients to work with the same backend.[^xmms2about][^xmms2code]

Despite the name, XMMS2 was not the original three-window XMMS with a newer version number. It represented a different approach to music playback. The original XMMS 1.x line, BMP and Audacious, and XMMS2 should be understood as distinct projects with different goals.

Linux audio software was developing in several directions at once, and there was room for more than one answer to what a music player should be.

## 2007: One last birthday release

By the middle of the decade, development of the original XMMS had slowed substantially. Version 1.2.10 was followed by a very long silence. In the meantime, GTK+ 2 applications became commonplace and newer audio players grew around the old project.

Then, on 16 November 2007, XMMS 1.2.11 appeared. Its release notes gave it a particularly apt subtitle: “The '1211 days since last release' release.” They also noted that XMMS had turned ten the previous day.[^news][^changelog]

It was not merely a commemorative version number. The release included fixes and improvements, including additions to remote playlist-queue control. But it did not change the fundamental GTK+ 1.x dependency. Version 1.2.11 became the final release of the original upstream project.[^news][^audacious]

The distribution maintainers faced a difficult practical decision. In July 2007, Debian maintainers publicly discussed removing XMMS, citing upstream inactivity, unresolved bugs and its old library dependencies. In January 2008, a formal removal request followed. The corresponding Ubuntu development mailing list also discussed the removal in November 2008.[^debianremove][^debianbug][^ubuntu]

For users who still enjoyed XMMS, that did not necessarily mean the end of listening. Some compiled it from source, while others maintained packages of their own. A surviving personal package repository at the Norwegian University of Science and Technology describes exactly this demand for XMMS after it disappeared from Debian and Ubuntu.[^packages]

XMMS had become old software, but it had not ceased to be useful software.

## 2026: Keeping the classic alive

There is a difference between preserving a screenshot of an old application and preserving the application itself. A screenshot remembers how it looked. A working player remembers what it felt like to use.

XMMS Classic is an independent, open-source continuation of the XMMS 1.2.11 codebase. It is not a new release by the original XMMS team, nor is it a fork of XMMS2 or Audacious. Its aim is to retain the recognizable XMMS experience while adapting the original software to modern Linux.[^classic][^architecture]

The modernization replaces the GTK+ 1.x foundations with GTK4 while retaining the classic skin model, the separate player, equalizer and playlist windows, and the familiar plugin architecture. Modern Linux also brings challenges that did not exist in 1997: on Wayland, for example, the classic skinned panels use XWayland to retain their docking behavior, while other windows can run natively on Wayland.[^architecture]

The original code still matters. It is the foundation of the player, not simply a visual reference for a completely unrelated application. At the same time, preservation does not mean freezing every technical decision made in the 1990s. Updating dependencies, maintaining plugins and making the software work reliably on current systems are part of keeping it alive.

There is still room for a little fun, too. The modern project's Santa DJ visualization is a playful example of the same spirit that made the old plugin ecosystem so enjoyable: a music player that can be both practical and delightfully unnecessary at the same time.[^homepage]

Nearly three decades after X11Amp first appeared, the premise remains refreshingly straightforward. You have music. You want to listen to it. You might even want to give your player a rather ridiculous skin.

Press Play.

## XMMS at a glance

| Year | Milestone |
| --- | --- |
| 1997 | X11Amp begins, developed by Peter and Mikael Alm. |
| 1998 | Early X11Amp versions circulate; Winamp skin support appears. |
| 1999 | X11Amp becomes XMMS, with sponsorship from 4Front Technologies. |
| 2000–2004 | XMMS becomes a familiar Linux audio application, with an active plugin ecosystem. |
| 2003 | Beep Media Player emerges as a GTK+ 2 port. |
| 2005 | The BMP lineage continues in Audacious; XMMS2 develops a separate client-server approach. |
| 2007 | XMMS 1.2.11, the final original release, arrives one day after the project's tenth anniversary. |
| 2008 | Debian removes XMMS; Ubuntu users also face its disappearance from the official repositories. |
| 2026 | XMMS Classic brings the original codebase forward to modern GTK4-based Linux systems. |

## Explore the history yourself

The original project's release files, old Linux documentation and mailing-list archives remain fascinating reading. For an especially good snapshot of the player in its prime, see Dave Phillips's [2004 Linux Journal article on XMMS plugins](https://www.linuxjournal.com/article/7273). The [Audacious history page](https://audacious-media-player.org/history) also provides downloads of the last original XMMS and BMP source releases.

To see how the original design lives on today, read the [XMMS Classic architecture page](architecture.html), browse the [source code](https://github.com/xmms-classic/xmms-classic), or [return to the homepage](./) and try the player yourself.

## Sources and notes

The earliest years are reconstructed from surviving contemporary documentation and later project histories. Release notes and mailing-list records take precedence where available. Dates in the timeline refer to the original projects, not to later packaging or mirroring dates.

[^prehistory]: XMMS2 project wiki, [History / Prehistory](https://web.archive.org/web/20100828120028/http://xmms2.org/wiki/History/Prehistory), archived 28 August 2010. Also available as a [mirror of the project wiki](https://github-wiki-see.page/m/nesciens/xmms2-wiki/wiki/History-Prehistory). A retrospective chronology of Winamp, X11Amp and XMMS; the precise early skin-support date rests on retrospective records.
[^debian1998]: Ben Gertzfield, [Intention to package x11amp](https://lists.debian.org/debian-devel/1998/05/msg00407.html), Debian development mailing list, 7 May 1998.
[^debian1998nov]: Debian development mailing list, [discussion of x11ampg licensing and distribution](https://lists.debian.org/debian-devel/1998/11/msg00573.html), 7 November 1998.
[^howto]: Jeff Tranter, [Linux Sound Playing HOWTO](https://www.ibiblio.org/pub/linux/docs/howto/other-formats/html_single/Sound-Playing-HOWTO.html), section on X11Amp.
[^sponsor]: 4Front Technologies, [historical press archive](https://open-sound-system.github.io/4Front-Tech-Website/press.html).
[^slashdot]: Slashdot, [X11Amp Changes Name To XMMS And Gets Sponsored](https://news.slashdot.org/story/99/06/11/1540224/x11amp-changes-name-to-xmms-and-gets-sponsored), 11 June 1999.
[^readme]: XMMS development team, [XMMS 1.2.11 README](https://fossies.org/linux/xmms/README), archived source documentation. See also the [Debian source archive's XMMS README](https://sources.debian.org/src/xmms/1%3A1.2.10%2B20061101-1etch1/README) and the [source archive linked by Audacious](https://audacious-media-player.org/history).
[^redhat61]: Red Hat Linux 6.1, [reference guide package descriptions](https://legacy.redhat.com/pub/redhat/linux/6.1/en/os/i386/doc/rhref/x8228.htm), including XMMS 0.9.1.
[^redhat70]: Red Hat Linux 7.0, [original i386 RPM archive](https://legacy.redhat.com/pub/redhat/linux/7.0/en/os/i386/RedHat/RPMS/), including XMMS 1.2.2.
[^redhat73]: Red Hat Linux 7.3, [Official Getting Started Guide: Playing MP3s](https://legacy.redhat.com/pub/redhat/linux/7.3/de/doc/RH-DOCS/rhl-gsg-en-7.3/s1-play-mp3s.html).
[^ljplugins]: Dave Phillips, [Getting the Most from XMMS with Plugins](https://www.linuxjournal.com/article/7273), *Linux Journal*, 1 March 2004. Contemporary description of the awards, interface, formats and third-party extensions.
[^freebsd]: FreeBSD, [5.3-RELEASE amd64 audio package archive](https://archive.freebsd.org/ports/amd64/packages-5.3-release/audio/), 2004.
[^fsm]: *Free Software Magazine*, [From XMMS to Audacious](https://freesoftwaremagazine.com/articles/from_xmms_to_audacious/), discussion of GTK incompatibility and the fork lineage.
[^bmp]: Beep Media Player, [historical SourceForge releases](https://sourceforge.net/projects/beepmp/files/OldFiles/), including November 2003 builds.
[^audacious]: Audacious development team, [History](https://audacious-media-player.org/history), with historical source downloads and an account of the XMMS–BMP–Audacious lineage.
[^xmms2about]: XMMS2 project, [About XMMS2](https://web.archive.org/web/20100417140444/https://xmms2.org/wiki/About), archived 17 April 2010.
[^xmms2code]: XMMS2 project, [source repositories](https://github.com/xmms2).
[^news]: XMMS development team, [XMMS 1.2.11 NEWS](https://fossies.org/linux/xmms/NEWS), 16 November 2007; also available in a [source mirror](https://raw.githubusercontent.com/sedwards/xmms/master/NEWS).
[^changelog]: XMMS development team, [XMMS 1.2.11 ChangeLog](https://fossies.org/linux/xmms/ChangeLog), 16 November 2007.
[^debianremove]: Debian development discussion, [Considerations for 'xmms' removal from Debian](https://lwn.net/Articles/240518/), reproduced by LWN in July 2007.
[^debianbug]: Debian bug tracker, [Bug #461309: removal of xmms](https://bugs.debian.org/461309), January 2008.
[^ubuntu]: Ubuntu development mailing list, [package removal explanation?](https://lists.ubuntu.com/archives/ubuntu-devel/2008-November/026876.html), November 2008.
[^packages]: [XMMS packages for Debian and Ubuntu](https://www.pvv.ntnu.no/~knuta/xmms/), a historical third-party package page documenting continued user demand.
[^classic]: XMMS Classic, [source repository and project README](https://github.com/xmms-classic/xmms-classic).
[^architecture]: XMMS Classic, [Player architecture](https://xmms-classic.github.io/architecture.html), project documentation.
[^homepage]: XMMS Classic, [project homepage](https://xmms-classic.github.io/), including the Santa DJ visualization demonstration.
