"""Send concurrent requests and verify every configured worker serves traffic."""

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
from time import monotonic, sleep
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen
from uuid import UUID


def call(url, payload=None):
    if payload is None:
        request = Request(url)
    else:
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        request = Request(url, data=body, headers={"Content-Type": "application/json"})
    with urlopen(request, timeout=25) as response:
        return json.load(response)


def wait_for_workers(url, expected):
    deadline = monotonic() + 60
    while monotonic() < deadline:
        try:
            if call(f"{url}/health").get("workers") == expected:
                return
        except (URLError, TimeoutError):
            pass
        sleep(0.5)
    raise RuntimeError(f"Expected {expected} connected worker(s) within 60 seconds")


def analyze(url, index):
    text = "Кот кот ПЁС. Пёс, чай! " * (1 + index % 20)
    repeats = 1 + index % 20
    expected = {
        "characters": len(text),
        "words": 5 * repeats,
        "unique_words": 3,
        "top_words": [
            {"word": "кот", "count": 2 * repeats},
            {"word": "пёс", "count": 2 * repeats},
            {"word": "чай", "count": repeats},
        ],
    }
    result = call(f"{url}/analyze", {"text": text})
    worker = result.pop("worker")
    request_id = UUID(result.pop("request_id"))
    if not worker or result != expected:
        raise AssertionError(f"Incorrect response for request {index}: {result}")
    return worker, request_id


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default="http://127.0.0.1:8080")
    parser.add_argument("--workers", type=int, required=True)
    parser.add_argument("--requests", type=int, default=60)
    args = parser.parse_args()
    if not 1 <= args.workers <= args.requests:
        parser.error("require 1 <= workers <= requests")

    url = args.url.rstrip("/")
    wait_for_workers(url, args.workers)
    started = monotonic()
    with ThreadPoolExecutor(max_workers=12) as executor:
        results = list(executor.map(lambda index: analyze(url, index), range(args.requests)))
    elapsed = monotonic() - started

    distribution = Counter(worker for worker, _ in results)
    if len({request_id for _, request_id in results}) != args.requests:
        raise AssertionError("Request IDs are not unique")
    if len(distribution) != args.workers:
        raise AssertionError(f"Expected {args.workers} workers, observed {dict(distribution)}")

    try:
        call(f"{url}/analyze", {"text": " "})
    except HTTPError as error:
        with error:
            if error.code != 400 or not json.load(error).get("error"):
                raise
    else:
        raise AssertionError("The API accepted blank text")

    print(f"OK: {args.requests}/{args.requests} requests, {args.workers} worker(s), {elapsed:.2f} s")
    for worker, count in sorted(distribution.items()):
        print(f"  {worker}: {count}")
    print("OK: blank text rejected with HTTP 400")


if __name__ == "__main__":
    main()
