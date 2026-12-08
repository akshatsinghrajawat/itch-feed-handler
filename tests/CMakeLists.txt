foreach(name smoke_test bytes_test framing_test decode_book_test decode_admin_test
             decode_trade_test dispatch_test malformed_test)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE itch itch_options)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
