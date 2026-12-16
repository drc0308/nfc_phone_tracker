"""Asks the C++ app which tag is on the reader, over its Unix socket.

Protocol: connect, read one line, and the server closes the connection. The
line is the active tag's hex UID, or empty when no tag is on.
"""

from __future__ import annotations
import socket

# The C++ loop can pause about 1 s while it skips a tag.
SOCKET_TIMEOUT_S = 3


def get_active(sock_path) -> dict:
  """Returns the tag on the reader right now.

  Use the standard-library socket module (AF_UNIX, SOCK_STREAM) with a short
  timeout so a stuck app can't hang a web request.

  Args:
    sock_path: The C++ app's socket, e.g. '/tmp/nfc-tracker.sock'.

  Returns:
    {'running': True, 'uid': '04A1...' or None} if the app answered, or
    {'running': False, 'uid': None} if it isn't running (the socket file is
    missing, the connection is refused, or it timed out).
  """
  try:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as tag_socket:
      tag_socket.settimeout(SOCKET_TIMEOUT_S)
      tag_socket.connect(sock_path)
      # The socket is basically a file here
      with tag_socket.makefile() as tag_file:
        line = tag_file.readline()
  except OSError:
    return {'running': False, 'uid': None}
  # No newline: the app closed before sending the whole line.
  if not line.endswith('\n'):
    return {'running': False, 'uid': None}
  return {'running': True, 'uid': line.strip() or None}
