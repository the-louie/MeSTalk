# Security

MeSTalk is a chat program for a 1990s home computer with no memory protection, so its attack surface
is small. One part matters: MeSTalk parses frames that come from the radio, and the radio relays text
and names sent by anyone on the mesh. A malformed frame or message that crashes MeSTalk, or makes it
write outside its buffers, is a security bug.

## Reporting

Please report security bugs privately through GitHub's **"Report a vulnerability"** button on the
repository's Security tab, not in a public issue. Include the frame or message that triggers it if you
can.

## Supported versions

Only the latest release gets fixes.
