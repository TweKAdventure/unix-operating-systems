"""HTTP gateway for text-analysis requests."""

import json
from time import monotonic
from uuid import uuid4

import pika
from flask import Flask, request
from werkzeug.exceptions import HTTPException

from messaging import MAX_TEXT_LENGTH, REPLY_TIMEOUT, TASK_QUEUE, connect, declare_tasks, encode

app = Flask(__name__)
app.config["MAX_CONTENT_LENGTH"] = 1024 * 1024
app.json.ensure_ascii = False


@app.errorhandler(HTTPException)
def http_error(error):
    return {"error": error.description}, error.code


@app.get("/health")
def health():
    try:
        with connect() as connection:
            consumers = declare_tasks(connection.channel()).method.consumer_count
    except pika.exceptions.AMQPError:
        return {"status": "broker_unavailable"}, 503
    status = "ok" if consumers else "no_workers"
    return {"status": status, "workers": consumers}, 200 if consumers else 503


@app.post("/analyze")
def analyze():
    payload = request.get_json()
    text = payload.get("text") if isinstance(payload, dict) else None
    if not isinstance(text, str) or not text.strip() or len(text) > MAX_TEXT_LENGTH:
        return {"error": f"text must be a nonblank string of up to {MAX_TEXT_LENGTH} characters"}, 400
    try:
        text.encode("utf-8")
    except UnicodeEncodeError:
        return {"error": "text must contain valid Unicode"}, 400

    try:
        with connect() as connection:
            channel = connection.channel()
            if not declare_tasks(channel).method.consumer_count:
                return {"error": "no workers available"}, 503
            reply_queue = channel.queue_declare(queue="", exclusive=True).method.queue
            request_id = str(uuid4())
            channel.confirm_delivery()

            def receive_reply(_channel, method, properties, body):
                nonlocal result
                if properties.correlation_id == request_id:
                    result = json.loads(body)
                channel.basic_ack(method.delivery_tag)

            result = None
            channel.basic_consume(reply_queue, receive_reply)
            channel.basic_publish(
                exchange="",
                routing_key=TASK_QUEUE,
                body=encode({"text": text}),
                properties=pika.BasicProperties(
                    content_type="application/json",
                    correlation_id=request_id,
                    reply_to=reply_queue,
                    delivery_mode=2,
                    expiration=str(REPLY_TIMEOUT * 1000),
                ),
                mandatory=True,
            )

            deadline = monotonic() + REPLY_TIMEOUT
            while result is None and (remaining := deadline - monotonic()) > 0:
                connection.process_data_events(time_limit=remaining)
            if result is None:
                return {"error": "worker response timed out"}, 504
            return {"request_id": request_id, **result}
    except pika.exceptions.AMQPError:
        app.logger.warning("AMQP request failed", exc_info=True)
        return {"error": "broker unavailable"}, 503
