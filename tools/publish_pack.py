"""Puts a shot pack in the online list that the plugin shows under "From Maktuf's videos".

python publish_pack.py FOLDER "My pack.fpc" "Title" https://youtu.be/...
python publish_pack.py FOLDER "My pack.fpc" "Title" https://youtu.be/... "Creator" https://www.youtube.com/@creator
python publish_pack.py FOLDER --remove my-pack.fpc

FOLDER is a copy of the pulse-maktuf/shot-packs repository. This only changes that
folder: nothing is online until it is pushed. The .fpc file comes from the plugin
(Shot pack options > Share as a file). Publishing the same title again updates the
pack: players who have it see "Update". Without a creator it is Maktuf's.
"""
import datetime
import pathlib
import re
import shutil
import sys

if not 4 <= len(sys.argv) <= 7:
    sys.exit(__doc__)
folder = pathlib.Path(sys.argv[1])
index = folder / "index.txt"
lines = index.read_text("utf-8").splitlines() if index.exists() else []


def without(name):
    return [line for line in lines if line.split("|")[0] != name]


if sys.argv[2] == "--remove":
    name = sys.argv[3]
    if len(without(name)) == len(lines):
        sys.exit("That pack isn't in the list: " + name)
    lines = without(name)  # The file stays, so nobody's download breaks halfway.
    print("Removed from the list:", name)
else:
    source, title = pathlib.Path(sys.argv[2]), sys.argv[3].strip()
    video, creator, channel = (sys.argv[4:] + ["", "", ""])[:3]
    creator = creator.strip()
    data = source.read_bytes()
    if data[:8] != b"FPCPACK1" or len(data) > 20 * 1024 * 1024:
        sys.exit("That isn't a shot pack file, or it is over 20 MB.")
    if not title or len(title.encode()) > 100 or "|" in title or not title.isprintable() or not title.isascii():
        sys.exit("The title needs 1 to 100 normal letters, without |")
    if creator and (len(creator) > 40 or "|" in creator or not creator.isprintable() or not creator.isascii()):
        sys.exit("The creator's name needs 1 to 40 normal letters, without |")
    if channel and not re.fullmatch(r"https://www\.youtube\.com/[A-Za-z0-9\-_./@]+", channel):
        sys.exit("The channel must start with https://www.youtube.com/")
    if video and not re.fullmatch(r"https://(www\.youtube\.com|youtu\.be)/[A-Za-z0-9\-_./:?=&]+", video):
        sys.exit("The video link must start with https://youtu.be/ or https://www.youtube.com/")
    name = re.sub(r"[^a-z0-9]+", "-", (creator + " " + title).lower()).strip("-")[:90] + ".fpc"
    if name == ".fpc":
        sys.exit("The title needs a letter or a number.")
    # The date tells players that there is a newer version.
    today = datetime.date.today().isoformat()
    old = [line.split("|")[1] for line in lines if line.split("|")[0] == name]
    if old and old[0] == today and (folder / name).read_bytes() != data:
        sys.exit("You already published this one today. Players only see an update with a new date, so do it tomorrow.")
    shutil.copyfile(source, folder / name)
    lines = ["|".join([name, today, title, video] + ([creator, channel] if creator else []))] + without(name)
    print("Updated:" if old else "Added:", lines[0])
index.write_text("\n".join(lines) + "\n", "utf-8", newline="\n")
