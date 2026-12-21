// Package main does it.
package main

import (
	"errors"
	"fmt"
)

// Client talks.
type Client struct {
	URL string
}

// Name returns it.
func (c *Client) Name() (string, error) {
	for i := 0; i < 3; i++ {
		fmt.Println(i,
			"a")
	}
	switch c.URL {
	case "":
		return "", errors.New("no address")
	}
	if v, ok := m[c.URL]; ok {
		return v, nil
	}
	return `a
    raw`, nil
}
