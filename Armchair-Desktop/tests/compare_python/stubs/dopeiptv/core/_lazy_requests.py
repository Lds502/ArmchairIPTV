class RequestException(Exception): pass
class Timeout(RequestException): pass
class ConnectionError(RequestException): pass
class _Session:
    def __init__(self): self.headers = {}; self.proxies = {}
class requests:
    RequestException = RequestException
    Timeout = Timeout
    ConnectionError = ConnectionError
    Session = _Session
class HTTPError(RequestException): pass
requests.HTTPError = HTTPError
class HTTPBasicAuth:
    def __init__(self, user, password): self.user = user; self.password = password
class HTTPDigestAuth(HTTPBasicAuth): pass
requests.auth = type("auth", (), {"HTTPBasicAuth": HTTPBasicAuth, "HTTPDigestAuth": HTTPDigestAuth})
