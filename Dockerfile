FROM gcc:13

WORKDIR /app

COPY . .

RUN gcc src/server.c -o server

EXPOSE 8080

CMD ["./server"]
