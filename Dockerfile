# Daily Life Forgotten Task Detector — container image
# The C binary is its own HTTP server: it serves the frontend and the JSON API.
#
#   docker build -t dfltd .
#   docker run -p 8080:8080 -v dfltd-data:/app/data dfltd

FROM gcc:13-bookworm AS build
WORKDIR /src
COPY Makefile ./
COPY backend ./backend
RUN make

FROM debian:bookworm-slim
WORKDIR /app
COPY --from=build /src/dfltd ./dfltd
COPY frontend ./frontend
RUN mkdir -p /app/data

ENV PORT=8080
EXPOSE 8080
VOLUME ["/app/data"]

# PORT is honoured so hosts such as Render/Railway/Fly can inject their own.
CMD ["sh", "-c", "exec ./dfltd --port ${PORT:-8080} --data /app/data --static /app/frontend"]
