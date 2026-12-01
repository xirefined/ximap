# What's changing

One small file per change, named after it (`even-border.md`), holding the changelog's lines exactly as they should
read:

    - The map's border is as thick on every side without xihdui.

Lines only contributors care about start `- For contributors: `. No heading and no version: the files wait here until a
release, which gathers them into CHANGELOG.md under its version, in the order they came onto main, and deletes them
([TECHNICAL.md, "Versions and releases"](../TECHNICAL.md#versions-and-releases)). `python tools/xiver.py pending`
shows what is waiting. Nobody edits CHANGELOG.md or `addon.version` by hand, so two changes never collide there.
