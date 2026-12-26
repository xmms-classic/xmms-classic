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

The rename also produced a little confusion. On 1 October 1999, a Debian contributor went looking for the X11Amp sources on the distribution's FTP server and found them missing. The explanation in the resulting mailing-list thread was wonderfully simple: the player was now called XMMS.[^renameletter] A change of name could look remarkably like the disappearance of a favorite program in the days before modern package search tools.

There was an audience eager to hear from the people behind it, too. The 26 August 1999 edition of *Linux Weekly News* reported that LinuxPower had interviewed Peter Alm, Olle Hallnäs and Thomas Nilsson. The original interview has not been recovered here, but its surviving announcement is a contemporary record of the team receiving attention from the Linux press.[^linuxpower]

XMMS also made its way into major Linux distributions. Red Hat Linux 6.1 listed XMMS 0.9.1 in its reference documentation, and Red Hat Linux 7.0 included version 1.2.2 in its package archive. By the time of Red Hat Linux 7.3, the official getting-started guide devoted a section to using XMMS for MP3 playback.[^redhat61][^redhat70][^redhat73]

For many users, it was no longer a program they had to go looking for. It was part of the Linux desktop experience.

By 28 January 2000, the release of XMMS 1.0.0 was news on Slashdot. The ensuing conversation ranged from hardware-assisted MP3 decoding to ideas for automatically finding similar music. It is an enjoyable snapshot of a time when listening to music on a computer was still a subject for experimentation, rather than simply a service to subscribe to.[^slashdot100]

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

### A music player that could talk to the rest of your desktop

One particularly entertaining account survives on Everything2, written on 7 March 2002 by the pseudonymous developer WWWWolf. Their XMMS setup combined a vast playlist, multimedia keyboard controls and an infrared remote that originally came with a television card. Using their own InfoPipe plugin and the Festival speech synthesizer, they even arranged for track titles to be spoken aloud. Song information also appeared on their webcam page.[^infopipe]

This was not an official XMMS feature demonstration. It was something better: a user describing how they had made the player fit their own life. A small, programmable music player could become the center of a home-made entertainment system, complete with its own remote control and announcer.

The original developer mailing list was another place where people could discuss extensions to the player. The project's FAQ directed readers to `xmms-devel`, then operated via Majordomo. A surviving XMMS2 wiki page later collected references to discussions from 2005 and 2006 about IPv6, command-line behavior, URL decoding, playlists and remote status queries. Those original messages are not all retrievable today, but the index gives a sense of the practical problems still attracting developers' attention.[^xmmsfaq][^xmms1index]

### In the IRC channels: a surprisingly quick little player

The original XMMS IRC archives have proved elusive, but some conversations about the player survived in the public logs of neighboring projects. In a 2001 GStreamer development chat, a participant using the nickname `sienap` reported that XMMS occupied around nine megabytes of memory on their machine. They were puzzled that it seemed faster than the standalone mpg123 decoder, given that XMMS used mpg123 code. Another participant, `wtay`, suggested that XMMS's developers had extensively modified it.[^gstperformance]

This is an informal observation, not a reproducible benchmark. Still, it captures something about the player's place in the early Linux multimedia world: other developers were studying how it worked and wondering what they could learn from it. In another GStreamer log, participants discussed the possibility of connecting GStreamer and XMMS through plugins, and expressed interest in a future XMMS2 using their framework. That was an aspiration in a chat room, not evidence that the later XMMS2 was built on GStreamer.[^gstplugins]

In those days, a discussion about music players could turn into an argument about decoder internals before the next song had even finished.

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

According to the XMMS2 team's retrospective chronology, the project began in late 2002 with Peter Alm and Tobias Rundström discussing a new player during a dull day at work. The first concept was a reusable C++ library; the project subsequently evolved into the separate playback service and clients that became its distinguishing feature. Its archived README explicitly describes the shortcomings of the original framework as a motivation for starting over.[^xmms2ancient][^xmms2readme]

The successor also inherited something rather less technical: a sense of humor. In November 2006, the XMMS2 wiki preserved a mock prayer from IRC addressed to the departed XMMS1, joking about its disappearance from Gentoo and asking for patches to XMMS2. It was titled *XMMS2 prayer*. The same wiki documents regular IRC meetings beginning that month, complete with agendas, minutes and occasionally transcripts.[^xmms2jokes][^xmms2meetings] The successor's community was already making jokes about the old player's mortality before its last release had even appeared.

Linux audio software was developing in several directions at once, and there was room for more than one answer to what a music player should be.

## 2007: One last birthday release

By the middle of the decade, development of the original XMMS had slowed substantially. Version 1.2.10 was followed by a very long silence. In the meantime, GTK+ 2 applications became commonplace and newer audio players grew around the old project.

Then, on 16 November 2007, XMMS 1.2.11 appeared. Its release notes gave it a particularly apt subtitle: “The '1211 days since last release' release.” They also noted that XMMS had turned ten the previous day.[^news][^changelog]

It was not merely a commemorative version number. The release included fixes and improvements, including additions to remote playlist-queue control. But it did not change the fundamental GTK+ 1.x dependency. Version 1.2.11 became the final release of the original upstream project.[^news][^audacious]

### When a music player became a distribution controversy

The arguments had already begun before the birthday release. On 23 October 2006, Gentoo developer Diego Elio Pettenò announced the planned removal of XMMS from Portage in a blog post titled *My personal birthday present…*. He described the player as unmaintained and suggested a number of alternatives. Keeping obsolete software in a distribution, he argued, created work that nobody was prepared to take on.[^gentoo]

Debian faced the same decision the following summer. A removal proposal circulated on 2 July 2007 listed 231 open bugs, the GTK+ 1.2 dependency and the lack of UTF-8 support. Yet the proposal also reported 11,029 installations in Debian's Popularity Contest (popcon), excluding users of plugins counted separately. That placed XMMS at rank 1,069 in that particular snapshot, ahead of the listed alternatives. These were voluntary package-reporting statistics, not a count of everyone who used the program, but they showed why removal was not an entirely straightforward decision.[^debianremove][^popcon]

On 8 July, Kapil Hari Paranjape suggested orphaning the package rather than immediately removing it. He pointed to the apparent size of the user base and the absence, in his view, of a clear migration path for users and plugin authors. Debian's Audacious maintainer Adam Cécile had offered a more optimistic assessment earlier that week: many plugins had already been incorporated into Audacious, and work had been done to adapt the crossfade plugin.[^kapil][^popcon]

The discussion was not just about how many plugins were available. It was also about what people expected from a music player. In July, Lionel Elie Mamane explained that he valued XMMS because it played the formats he needed without getting in his way. He summarized his position rather nicely: “I'm just a guy that wants sound-play to just work.”[^mamane]

By August the debate had grown sharper. Josselin Mouette argued that anyone wishing to retain XMMS in Debian needed to accept the maintenance responsibility for both the player and its obsolete toolkit. Julien Blache countered that the alternatives still had stability and usability problems; in his view, a good replacement should be available first. Ben Finney disagreed with that premise, while William Pitcock argued that the newer Audacious 1.3 release already addressed many of the complaints being made against it.[^blache][^finney][^pitcock]

Both sides were wrestling with legitimate problems. Users had a working player that they liked. Distribution maintainers had aging dependencies, bugs and limited time. Developers of newer players were not necessarily trying to reproduce every behavior of the original. And the compatibility of the plugins mattered just as much as the familiar appearance.

In January 2008 a formal Debian removal request followed.[^debianbug] The final 1.2.11 release had not reversed the broader trend.

### The listeners who refused to give up

In November 2008, Ubuntu developer Dustin Kirkland asked why XMMS had disappeared from Ubuntu's Universe repository. He acknowledged that upstream development had effectively stopped, but explained that the player remained reliable for his HTTP streaming needs and that he continued to build it in his own package archive for each Ubuntu release. Kees Cook replied with the Debian and Ubuntu removal records and suggested alternative players.[^ubuntu]

There is something very recognizable about this exchange: the software may have been obsolete from the perspective of a package maintainer, yet for a particular listener and a particular job it was still exactly the right tool.

Other users also compiled XMMS from source or maintained packages of their own. A surviving personal package repository at the Norwegian University of Science and Technology describes the continued demand for XMMS after it disappeared from Debian and Ubuntu.[^packages]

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
| 2000 | XMMS 1.0.0 is released. |
| 2000–2004 | XMMS becomes a familiar Linux audio application, with an active plugin ecosystem. |
| 2002 | The separate XMMS2 project begins. |
| 2003 | Beep Media Player emerges as a GTK+ 2 port. |
| 2005 | The BMP lineage continues in Audacious; XMMS2 develops a separate client-server approach. |
| 2006 | Gentoo announces its intention to remove XMMS from Portage. |
| 2007 | XMMS 1.2.11, the final original release, arrives one day after the project's tenth anniversary. |
| 2008 | Debian removes XMMS; Ubuntu users also face its disappearance from the official repositories. |
| 2026 | XMMS Classic brings the original codebase forward to modern GTK4-based Linux systems. |

## Explore the history yourself

The original project's release files, old Linux documentation and mailing-list archives remain fascinating reading. For an especially good snapshot of the player in its prime, see Dave Phillips's [2004 Linux Journal article on XMMS plugins](https://www.linuxjournal.com/article/7273). The [Audacious history page](https://audacious-media-player.org/history) also provides downloads of the last original XMMS and BMP source releases.

To see how the original design lives on today, read the [XMMS Classic architecture page](architecture.html), browse the [source code](https://github.com/xmms-classic/xmms-classic), or [return to the homepage](./) and try the player yourself.

## Sources and notes

The earliest years are reconstructed from surviving contemporary documentation and later project histories. Release notes and mailing-list records take precedence where available. Dates in the timeline refer to the original projects, not to later packaging or mirroring dates. Individual mailing-list posts and IRC remarks represent the views of their authors, not necessarily those of an entire project.

Two particularly intriguing early sources remain incomplete: the [13 June 1999 SlashNET developer discussion](https://web.archive.org/web/20070828/http://www.slashnet.org/forums/xmms-19990613.html), which is cited in later accounts, and the LinuxPower interview announced by LWN in August 1999. Their full texts could not be retrieved for this revision. The original `xmms-devel` messages indexed by the XMMS2 wiki were also not recovered directly; the index is cited only as evidence of the topics it lists.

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

[^renameletter]: Debian development mailing list, [Re: what happened to x11amp](https://lists.debian.org/debian-devel/1999/10/msg00093.html), October 1999. The reply quotes Kenneth Scharf's 1 October message.
[^linuxpower]: *Linux Weekly News*, [Development section, 26 August 1999](https://lwn.net/1999/0826/devel.php3), XMMS item. The surviving notice identifies the interviewees; the interview itself was not recovered.
[^slashdot100]: Slashdot, [XMMS 1.0.0 Released](https://news.slashdot.org/story/00/01/28/089230/xmms-100-released), 28 January 2000, including contemporary reader comments.
[^infopipe]: WWWWolf, [xmms](https://everything2.com/title/XMMS), Everything2, 7 March 2002. A contemporary, self-reported user setup, not a project announcement.
[^xmmsfaq]: XMMS team, [FAQ](https://fossies.org/linux/xmms/FAQ), General section, question g1.
[^xmms1index]: XMMS2 wiki, [Xmms1](https://github-wiki-see.page/m/xmms2/wiki/wiki/Xmms1), preserved index of XMMS1 issues and original `xmms-devel` messages. The index was accessible via search extracts, but the linked original message bodies could not be retrieved.
[^gstperformance]: GStreamer development mailing list, [Daily IRC logs](https://sourceforge.net/p/gstreamer/mailman/message/5843716/), 2001, conversation around 13:12–13:21. Public archived chat, accessed through indexed excerpts; not a formal performance test.
[^gstplugins]: GStreamer development mailing list, [Daily IRC logs](https://sourceforge.net/p/gstreamer/mailman/gstreamer-devel/thread/E14oHes-0004wY-00%40smash/), 2001, discussion around 04:38–04:40; see also [related archived log](https://sourceforge.net/p/gstreamer/mailman/gstreamer-devel/thread/E14jvw3-0005dm-00%40smash/). The suggestion is not evidence of a delivered integration.
[^xmms2ancient]: XMMS2 team, [History: Ancient](https://github-wiki-see.page/m/xmms2/wiki/wiki/History-Ancient), preserved retrospective project chronology.
[^xmms2readme]: XMMS2 team, [README in the Debian source archive](https://sources.debian.org/src/xmms2/0.2DrGonzo-4.1/README), contemporary description of the project's origins and goals.
[^xmms2jokes]: XMMS2 wiki, [IRC Quotes 2006](https://github-wiki-see.page/m/xmms2/wiki/wiki/IRC-Quotes-2006), entry for 21 November 2006. A curated humorous excerpt from the successor's IRC community, not a transcript of the original XMMS team.
[^xmms2meetings]: XMMS2 wiki, [IRC Meeting](https://github-wiki-see.page/m/xmms2/wiki/wiki/IRC-Meeting), describing the regular meetings begun on 20 November 2006; [wiki index](https://github-wiki-see.page/m/xmms2/wiki/wiki_index) lists surviving agendas and minutes.
[^gentoo]: Diego Elio Pettenò, [My personal birthday present…](https://flameeyes.blog/2006/10/23/my-personal-birthday-present/), 23 October 2006. Contemporary Gentoo developer blog post announcing planned removal.
[^popcon]: Adam Cécile, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/07/msg00027.html), 2 July 2007, including José Miguel Parrella Romero's quoted proposal and its popcon figures. Numbers describe the reporting population at that time, not worldwide usage.
[^kapil]: Kapil Hari Paranjape, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/07/msg00208.html), 8 July 2007.
[^mamane]: Lionel Elie Mamane, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/07/msg00317.html), 12 July 2007.
[^blache]: Julien Blache, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/08/msg00516.html), 10 August 2007, quoting Josselin Mouette's maintenance argument.
[^finney]: Ben Finney, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/08/msg00532.html), 11 August 2007.
[^pitcock]: William Pitcock, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/08/msg00564.html), 12 August 2007.
