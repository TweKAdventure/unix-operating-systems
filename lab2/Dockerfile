FROM alpine:3.22

RUN apk add --no-cache flock
COPY script.sh /usr/local/bin/lab2-worker

ENV DATA_DIR=/data
STOPSIGNAL SIGTERM
ENTRYPOINT ["/bin/sh", "/usr/local/bin/lab2-worker"]
